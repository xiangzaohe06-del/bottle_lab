import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
import subprocess
import threading
import queue
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cv2
import numpy as np
import events
from vision_runtime import (letterbox, decode_yolo11, names_dict, source_frames,
                            save_image, infer_stream, OnnxDetector)


class RealtimeTests(unittest.TestCase):
    def test_open_stdin_does_not_block_model_import_and_stop(self):
        root = Path(__file__).resolve().parents[1]
        code = '''import time
from events import run_worker, check_stop
def body():
    from ultralytics import YOLO
    print('MODEL_IMPORT_READY', flush=True)
    while True:
        check_stop()
        time.sleep(.02)
raise SystemExit(run_worker(body))
'''
        process = subprocess.Popen([sys.executable, '-u', '-c', code], cwd=root,
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   text=True, encoding='utf-8')
        messages = queue.Queue()
        output = []
        def read():
            for line in process.stdout:
                output.append(line); messages.put(line)
        reader = threading.Thread(target=read, daemon=True); reader.start()
        try:
            # Keep stdin open until imports finish: this reproduces QProcess.
            import time
            end = time.monotonic() + 20
            ready = False
            while time.monotonic() < end and not ready:
                try:
                    ready = 'MODEL_IMPORT_READY' in messages.get(timeout=.2)
                except queue.Empty:
                    if process.poll() is not None:
                        break
            self.assertTrue(ready, ''.join(output))
            process.stdin.write('{"command":"stop"}\n'); process.stdin.flush()
            self.assertEqual(process.wait(timeout=10), 130)
            reader.join(timeout=2)
            self.assertIn('"event": "stopped"', ''.join(output))
        finally:
            if process.poll() is None:
                try:
                    process.stdin.write('{"command":"stop"}\n'); process.stdin.flush(); process.stdin.close()
                    process.wait(timeout=5)
                except (OSError, subprocess.TimeoutExpired):
                    process.kill(); process.wait(timeout=5)
            if not process.stdin.closed:
                process.stdin.close()
            process.stdout.close()

    def test_json_event_is_framed_and_nonfinite_is_null(self):
        output = io.StringIO()
        with patch.object(events, '_event_file', None), contextlib.redirect_stdout(output):
            events.emit('metric', value=float('nan'), label='瓶子', count=np.int64(2))
        lines = [line for line in output.getvalue().splitlines() if line]
        self.assertEqual(len(lines), 1)
        self.assertTrue(lines[0].startswith(events.PREFIX))
        event = json.loads(lines[0][len(events.PREFIX):])
        self.assertEqual((event['protocol'], event['event'], event['label'], event['count']), (1, 'metric', '瓶子', 2))
        self.assertIsNone(event['value'])

    def test_letterbox_geometry_rgb_and_normalization(self):
        image = np.zeros((100, 200, 3), np.uint8)
        image[:, :, 0] = 255
        tensor, ratio, left, top = letterbox(image, 160, 160)
        self.assertEqual(tensor.shape, (1, 3, 160, 160))
        self.assertEqual((ratio, left, top), (.8, 0, 40))
        self.assertEqual(float(tensor[0, 2, 80, 80]), 1.)
        self.assertEqual(float(tensor[0, 0, 80, 80]), 0.)
        self.assertAlmostEqual(float(tensor[0, 0, 0, 0]), 114/255, places=6)

    def test_nms_and_box_coordinates(self):
        rows = np.array([[50, 50, 40, 40, .9], [51, 51, 40, 40, .8], [150, 50, 20, 20, .7]], dtype=np.float32)
        boxes = decode_yolo11(rows.T[None], {0: 'bottle'}, (100, 200, 3), 1, 0, 0)
        self.assertEqual(len(boxes), 2)
        self.assertEqual(boxes[0]['xyxy'], [30., 30., 70., 70.])
        self.assertEqual(boxes[0]['class_id'], 0)

    def test_class_filter_and_invalid_output(self):
        rows = np.array([[50, 50, 40, 40, .1, .9], [150, 50, 20, 20, .95, .05]], dtype=np.float32)
        boxes = decode_yolo11(rows.T[None], {0: 'bottle', 1: 'cup'}, (100, 200, 3), 1, 0, 0)
        self.assertEqual(len(boxes), 1)
        self.assertEqual(boxes[0]['xyxy'], [140., 40., 160., 60.])
        with self.assertRaises(ValueError):
            decode_yolo11(np.zeros((1, 7, 10)), {0: 'bottle'}, (100, 200, 3), 1, 0, 0)
        rows[0, 0] = np.nan
        with self.assertRaises(ValueError):
            decode_yolo11(rows.T[None], {0: 'bottle', 1: 'cup'}, (100, 200, 3), 1, 0, 0)

    def test_metadata_parser_is_not_eval(self):
        self.assertEqual(names_dict("{0: 'bottle'}"), {0: 'bottle'})
        self.assertEqual(names_dict('["bottle"]'), {0: 'bottle'})
        with self.assertRaises((ValueError, SyntaxError)):
            names_dict("__import__('os').getcwd()")

    def test_unicode_paths_and_stream_result_files(self):
        class Detector:
            def predict(self, image, confidence, iou):
                return [{'label': 'bottle', 'class_id': 0, 'confidence': .8, 'xyxy': [5., 6., 20., 30.]}], 2.0
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            images = root / '中文 样本'; images.mkdir()
            for name in ['a.jpg', 'b.jpg']:
                save_image(images/name, np.zeros((40, 60, 3), np.uint8))
            captured = []
            with patch('vision_runtime.emit', lambda event, **payload: captured.append((event, payload))):
                report = infer_stream(Detector(), images, root/'output')
            self.assertEqual((report['frames'], report['detections']), (2, 2))
            self.assertEqual([v[1]['index'] for v in captured], [1, 2])
            self.assertTrue((root/'output/frames/000002.jpg').is_file())
            self.assertTrue((root/'output/labels/000001.txt').read_text().startswith('0 '))
            self.assertEqual(json.loads((root/'output/results.json').read_text(encoding='utf-8'))['frames'], 2)

    def test_video_frame_limit(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)/'clip.avi'
            writer = cv2.VideoWriter(str(path), cv2.VideoWriter_fourcc(*'MJPG'), 5, (64, 48))
            if not writer.isOpened():
                self.skipTest('MJPG video encoder unavailable')
            for i in range(3):
                writer.write(np.full((48, 64, 3), i*40, np.uint8))
            writer.release()
            frames = list(source_frames(path, max_frames=2))
            self.assertEqual(len(frames), 2)
            self.assertEqual(frames[-1][0], 2)

    def test_fp32_onnx_cannot_impersonate_int8(self):
        import onnx
        from onnx import helper, TensorProto
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)/'fake_int8.onnx'
            input_info = helper.make_tensor_value_info('images', TensorProto.FLOAT, [1, 3, 32, 32])
            output_info = helper.make_tensor_value_info('output0', TensorProto.FLOAT, [1, 5, 1])
            constant = helper.make_tensor('value', TensorProto.FLOAT, [1, 5, 1], [0]*5)
            graph = helper.make_graph([helper.make_node('Constant', [], ['output0'], value=constant)],
                                      'fp32', [input_info], [output_info])
            model = helper.make_model(graph, opset_imports=[helper.make_opsetid('', 17)])
            model.ir_version = 10
            onnx.save(model, str(path))
            with self.assertRaisesRegex(ValueError, 'real INT8'):
                OnnxDetector(path, require_int8=True)


if __name__ == '__main__':
    unittest.main()
