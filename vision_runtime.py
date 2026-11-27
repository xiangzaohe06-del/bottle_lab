"""Shared PT/ONNX image input, YOLO11 decoding and result rendering."""
import ast
import json
import os
from pathlib import Path
import time
import cv2
import numpy as np
from events import check_stop, emit

IMAGE_EXTENSIONS = {'.jpg', '.jpeg', '.png', '.bmp', '.webp'}
VIDEO_EXTENSIONS = {'.mp4', '.avi', '.mov', '.mkv', '.wmv', '.m4v'}


def read_image(path):
    image = cv2.imdecode(np.fromfile(str(path), dtype=np.uint8), cv2.IMREAD_COLOR)
    if image is None:
        raise ValueError(f'Cannot decode image: {path}')
    return image


def save_image(path, image):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    ok, data = cv2.imencode('.jpg', image)
    if not ok:
        raise ValueError('Image encoding failed')
    temporary = path.with_name(path.name + '.tmp')
    data.tofile(str(temporary))
    temporary.replace(path)


def letterbox(image, height, width):
    h, w = image.shape[:2]
    ratio = min(width / w, height / h)
    resized_w, resized_h = round(w * ratio), round(h * ratio)
    resized = cv2.resize(image, (resized_w, resized_h), interpolation=cv2.INTER_LINEAR)
    left, top = (width-resized_w)//2, (height-resized_h)//2
    padded = cv2.copyMakeBorder(resized, top, height-resized_h-top,
                               left, width-resized_w-left, cv2.BORDER_CONSTANT, value=(114, 114, 114))
    tensor = padded[:, :, ::-1].transpose(2, 0, 1)[None].astype(np.float32) / 255.0
    return np.ascontiguousarray(tensor), ratio, left, top


def names_dict(value):
    if isinstance(value, str):
        try:
            value = json.loads(value)
        except ValueError:
            value = ast.literal_eval(value)
    if isinstance(value, list):
        value = dict(enumerate(value))
    if not isinstance(value, dict):
        raise ValueError('Model has no valid class-name metadata')
    result = {int(k): str(v) for k, v in value.items()}
    if sorted(result) != list(range(len(result))):
        raise ValueError('Class indices must be consecutive')
    return result


def bottle_index(names):
    for key, value in names.items():
        if value.casefold() == 'bottle':
            return key
    raise ValueError('This model has no bottle class')


def decode_yolo11(output, names, image_shape, ratio, left, top, confidence=0.25, iou=0.45):
    output = np.asarray(output)
    columns = 4 + len(names)
    if output.ndim != 3 or output.shape[0] != 1:
        raise ValueError(f'Expected YOLO11 raw detection output, received {output.shape}')
    if output.shape[1] == columns:
        rows = output[0].T
    elif output.shape[2] == columns:
        rows = output[0]
    else:
        raise ValueError(f'Unsupported output {output.shape}; export YOLO11 detection without embedded NMS')
    if not np.isfinite(rows).all():
        raise ValueError('Model output contains non-finite values')
    scores = rows[:, 4:]
    classes = scores.argmax(axis=1)
    maximum = scores.max(axis=1)
    selected = rows[(maximum >= confidence) & (classes == bottle_index(names))]
    scores = selected[:, 4:].max(axis=1)
    if not len(selected):
        return []
    boxes = selected[:, :4].copy()
    boxes[:, :2] -= boxes[:, 2:] / 2
    indices = cv2.dnn.NMSBoxes(boxes.tolist(), scores.tolist(), confidence, iou, top_k=300)
    h, w = image_shape[:2]
    detections = []
    for index in np.asarray(indices).reshape(-1):
        x, y, bw, bh = boxes[index]
        x1, x2 = np.clip([(x-left)/ratio, (x+bw-left)/ratio], 0, w)
        y1, y2 = np.clip([(y-top)/ratio, (y+bh-top)/ratio], 0, h)
        if x2 <= x1 or y2 <= y1:
            continue
        detections.append({'class_id': 0, 'source_class_id': bottle_index(names), 'label': 'bottle',
                           'confidence': float(scores[index]),
                           'xyxy': [float(x1), float(y1), float(x2), float(y2)]})
    return detections


class OnnxDetector:
    def __init__(self, path, require_int8=False):
        import onnxruntime as ort
        self.path = Path(path).resolve()
        self.int8 = False
        if require_int8:
            import onnx
            graph = onnx.load(str(self.path), load_external_data=False)
            self.int8 = (any(node.op_type == 'QuantizeLinear' for node in graph.graph.node) and
                         any(t.data_type == onnx.TensorProto.INT8 for t in graph.graph.initializer))
            if not self.int8:
                raise ValueError('Select a real INT8 QDQ model; a regular FP32 ONNX file is not quantized')
        options = ort.SessionOptions()
        options.intra_op_num_threads = min(4, os.cpu_count() or 1)
        options.inter_op_num_threads = 1
        self.session = ort.InferenceSession(str(self.path), options, providers=['CPUExecutionProvider'])
        input_info = self.session.get_inputs()[0]
        shape = input_info.shape
        if input_info.type != 'tensor(float)' or len(shape) != 4 or shape[:2] != [1, 3] or not all(isinstance(x, int) and x > 0 for x in shape[2:]):
            raise ValueError(f'Use a static batch-1 float-input ONNX export, received {shape}')
        self.height, self.width = shape[2:]
        self.input_name = input_info.name
        self.names = names_dict(self.session.get_modelmeta().custom_metadata_map.get('names'))
        bottle_index(self.names)

    def raw(self, image):
        tensor, ratio, left, top = letterbox(image, self.height, self.width)
        started = time.perf_counter()
        outputs = self.session.run(None, {self.input_name: tensor})
        elapsed = (time.perf_counter()-started)*1000
        if not np.isfinite(outputs[0]).all():
            raise ValueError('Non-finite ONNX output')
        return outputs[0], elapsed, ratio, left, top

    def predict(self, image, confidence, iou):
        output, elapsed, ratio, left, top = self.raw(image)
        return decode_yolo11(output, self.names, image.shape, ratio, left, top, confidence, iou), elapsed


class PtDetector:
    def __init__(self, path, imgsz=160, device='cpu'):
        from ultralytics import YOLO
        self.model = YOLO(str(path))
        self.names = names_dict(self.model.names)
        self.bottle = bottle_index(self.names)
        self.imgsz, self.device = imgsz, device

    def predict(self, image, confidence, iou):
        result = self.model.predict(source=image, conf=confidence, iou=iou, imgsz=self.imgsz,
                                    device=self.device, classes=[self.bottle], verbose=False)[0]
        detections = []
        for box in result.boxes:
            detections.append({'class_id': 0, 'source_class_id': int(box.cls.item()), 'label': 'bottle',
                               'confidence': float(box.conf.item()), 'xyxy': box.xyxy[0].cpu().tolist()})
        return detections, float(result.speed['inference'])


def source_frames(source, max_frames=300):
    source = str(source)
    path = Path(source)
    if path.is_dir():
        files = sorted(p for p in path.iterdir() if p.is_file() and p.suffix.lower() in IMAGE_EXTENSIONS)
        if not files:
            raise ValueError('Source folder has no supported images')
        files = files[:max_frames]
        for index, image in enumerate(files, 1):
            check_stop()
            yield index, len(files), str(image.resolve()), read_image(image)
    elif path.is_file() and path.suffix.lower() in IMAGE_EXTENSIONS:
        yield 1, 1, str(path.resolve()), read_image(path)
    elif source == '0' or (path.is_file() and path.suffix.lower() in VIDEO_EXTENSIONS):
        capture = cv2.VideoCapture(0 if source == '0' else str(path.resolve()))
        try:
            if not capture.isOpened():
                raise ValueError('Cannot open video/camera')
            count = int(capture.get(cv2.CAP_PROP_FRAME_COUNT))
            total = min(count, max_frames) if count > 0 else 0
            seen = 0
            while seen < max_frames:
                check_stop()
                ok, frame = capture.read()
                if not ok:
                    break
                seen += 1
                yield seen, total, source, frame
            if seen == 0:
                raise ValueError('Video/camera returned no frames')
        finally:
            capture.release()
    else:
        raise ValueError('Select an image, image folder, video file, or camera 0')


def render_detections(image, detections):
    result = image.copy()
    for detection in detections:
        x1, y1, x2, y2 = map(round, detection['xyxy'])
        cv2.rectangle(result, (x1, y1), (x2, y2), (0, 230, 154), 2)
        text = f"bottle {detection['confidence']:.3f}"
        cv2.putText(result, text, (x1, max(18, y1-5)), cv2.FONT_HERSHEY_SIMPLEX, .5, (0, 200, 80), 1, cv2.LINE_AA)
    if not detections:
        cv2.putText(result, 'No bottle above threshold', (12, 25), cv2.FONT_HERSHEY_SIMPLEX, .6, (0, 180, 255), 2)
    return result


def infer_stream(detector, source, output, confidence=.25, iou=.45, max_frames=300, stage='inference'):
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    records = []
    for index, total, source_name, image in source_frames(source, max_frames):
        check_stop()
        started = time.perf_counter()
        detections, inference_ms = detector.predict(image, confidence, iou)
        frame_path = output / 'frames' / f'{index:06d}.jpg'
        save_image(frame_path, render_detections(image, detections))
        h, w = image.shape[:2]
        labels = []
        for item in detections:
            x1, y1, x2, y2 = item['xyxy']
            labels.append(f'0 {(x1+x2)/2/w:.8f} {(y1+y2)/2/h:.8f} {(x2-x1)/w:.8f} {(y2-y1)/h:.8f}')
        label_file = output / 'labels' / f'{index:06d}.txt'
        label_file.parent.mkdir(exist_ok=True)
        label_file.write_text('\n'.join(labels)+ ('\n' if labels else ''), encoding='utf-8')
        end_to_end = (time.perf_counter()-started)*1000
        record = {'index': index, 'total': total, 'source': source_name, 'image': str(frame_path),
                  'width': w, 'height': h, 'detections': detections, 'inference_ms': inference_ms,
                  'end_to_end_ms': end_to_end, 'stage': stage}
        records.append(record)
        emit('frame', **record)
    summary = {'frames': len(records), 'detections': sum(len(r['detections']) for r in records),
               'mean_inference_ms': sum(r['inference_ms'] for r in records)/len(records),
               'confidence': confidence, 'iou': iou, 'records': records}
    (output / 'results.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding='utf-8')
    return summary
