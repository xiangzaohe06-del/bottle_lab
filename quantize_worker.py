"""Post-training static INT8 QDQ quantization with real-image calibration."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import time
from events import emit, run_worker, set_event_file, check_stop


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--weights', required=True)
    parser.add_argument('--data', required=True)
    parser.add_argument('--source', required=True, help='Images/video for post-quantization inference')
    parser.add_argument('--output', required=True)
    parser.add_argument('--imgsz', type=int, default=160)
    parser.add_argument('--samples', type=int, default=32)
    parser.add_argument('--conf', type=float, default=.25)
    parser.add_argument('--iou', type=float, default=.45)
    parser.add_argument('--max-frames', type=int, default=300)
    args = parser.parse_args()
    weights, output = Path(args.weights).resolve(), Path(args.output).resolve()
    if not weights.is_file() or weights.suffix.lower() not in {'.pt', '.onnx'}:
        raise ValueError('Select a .pt checkpoint or FP32 .onnx export')
    if args.samples < 1 or args.imgsz < 32 or args.imgsz % 32 or not 0 < args.conf <= 1 or not 0 < args.iou <= 1 or args.max_frames < 1:
        raise ValueError('Invalid quantization parameters')
    from training import validate_dataset
    dataset, counts = validate_dataset(args.data)
    calibration_dir = Path(dataset['path']) / dataset['train']
    from vision_runtime import IMAGE_EXTENSIONS, OnnxDetector, read_image, letterbox, infer_stream
    files = sorted(p for p in calibration_dir.iterdir() if p.suffix.lower() in IMAGE_EXTENSIONS)[:args.samples]
    if not files:
        raise ValueError('No calibration images')
    output.mkdir(parents=True, exist_ok=False)
    set_event_file(output / 'events.jsonl')
    emit('started', task='quantization', output=output, weights=weights,
         method='static INT8 QDQ, S8S8, per-channel Conv/MatMul, MinMax calibration')
    if len(files) < 300:
        emit('warning', message=f'Only {len(files)} calibration images: classroom pipeline demo; accuracy is not established')
    import onnx
    from onnxruntime.quantization import (CalibrationDataReader, CalibrationMethod, QuantFormat,
                                          QuantType, quantize_static)
    fp32, int8 = output / 'model.fp32.onnx', output / 'model.int8.onnx'
    check_stop()
    emit('progress', stage='export', current=0, total=1, message='Exporting FP32 ONNX')
    if weights.suffix.lower() == '.pt':
        from ultralytics import YOLO
        with tempfile.TemporaryDirectory(prefix='onnx_export_', dir=output) as temporary:
            checkpoint = Path(temporary) / 'source.pt'
            shutil.copy2(weights, checkpoint)
            exported = YOLO(str(checkpoint)).export(format='onnx', imgsz=args.imgsz, batch=1,
                         dynamic=False, simplify=False, opset=17, nms=False, device='cpu')
            shutil.copy2(exported, fp32)
    else:
        shutil.copy2(weights, fp32)
    graph = onnx.load(str(fp32))
    onnx.checker.check_model(graph)
    if any(n.op_type == 'QuantizeLinear' for n in graph.graph.node):
        raise ValueError('Input is already quantized; select the FP32 source model')
    float_detector = OnnxDetector(fp32)
    emit('progress', stage='export', current=1, total=1, message='FP32 ONNX exported and loaded')

    class Reader(CalibrationDataReader):
        def __init__(self):
            self.index = 0

        def get_next(self):
            check_stop()
            if self.index >= len(files):
                return None
            image = read_image(files[self.index])
            tensor, *_ = letterbox(image, float_detector.height, float_detector.width)
            self.index += 1
            emit('progress', stage='calibration', current=self.index, total=len(files),
                 message=f'Calibration image {self.index}/{len(files)}')
            return {float_detector.input_name: tensor}

    check_stop()
    emit('progress', stage='quantization', current=0, total=1, message='Quantizing supported Conv/MatMul nodes')
    started = time.perf_counter()
    quantize_static(str(fp32), str(int8), Reader(), quant_format=QuantFormat.QDQ,
                    activation_type=QuantType.QInt8, weight_type=QuantType.QInt8,
                    per_channel=True, calibrate_method=CalibrationMethod.MinMax,
                    op_types_to_quantize=['Conv', 'MatMul'],
                    extra_options={'ActivationSymmetric': True, 'WeightSymmetric': True})
    quantization_seconds = time.perf_counter()-started
    check_stop()
    quantized_graph = onnx.load(str(int8))
    onnx.checker.check_model(quantized_graph)
    integers = sum(t.data_type == onnx.TensorProto.INT8 for t in quantized_graph.graph.initializer)
    q_nodes = sum(n.op_type == 'QuantizeLinear' for n in quantized_graph.graph.node)
    if not integers or not q_nodes:
        raise RuntimeError('Quantizer produced no INT8 weights or QDQ nodes')
    int8_detector = OnnxDetector(int8, require_int8=True)
    emit('progress', stage='quantization', current=1, total=1, message='INT8 graph verified and loaded')
    emit('artifact', kind='int8_model', path=int8, fp32=fp32)

    # Identical CPU thread configuration; warmup is excluded from measured model-only time.
    probe = read_image(files[0])
    times = {}
    for label, detector in [('fp32', float_detector), ('int8', int8_detector)]:
        emit('progress', stage='benchmark', current=0, total=10, message=f'Benchmark {label}')
        for _ in range(3):
            check_stop(); detector.raw(probe)
        measured = []
        for index in range(10):
            check_stop()
            measured.append(detector.raw(probe)[1])
            emit('progress', stage='benchmark', current=index+1, total=10, message=f'Benchmark {label}')
        times[label] = sum(measured)/len(measured)
    report = {'method': 'ONNX Runtime static INT8 QDQ S8S8', 'op_types': ['Conv', 'MatMul'],
              'fp32': str(fp32), 'int8': str(int8), 'fp32_bytes': fp32.stat().st_size,
              'int8_bytes': int8.stat().st_size, 'size_ratio_int8_to_fp32': int8.stat().st_size/fp32.stat().st_size,
              'fp32_mean_ms': times['fp32'], 'int8_mean_ms': times['int8'],
              'speed_ratio_fp32_to_int8': times['fp32']/times['int8'],
              'quantization_seconds': quantization_seconds, 'int8_initializers': integers, 'quantize_nodes': q_nodes,
              'calibration_images': [{'path': str(p.resolve()), 'sha256': hashlib.sha256(p.read_bytes()).hexdigest()} for p in files],
              'dataset_counts': counts, 'input_shape': [1, 3, float_detector.height, float_detector.width],
              'benchmark': 'First calibration image; 3 warmups and 10 model-only CPU runs; excludes preprocessing/NMS/I/O',
              'accuracy_evaluated': False,
              'limitations': 'Small calibration set; mixed-precision graph; unsupported operations remain float; speedup is not guaranteed'}
    (output / 'quantization_report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    emit('quantization_report', **report)
    preview = infer_stream(int8_detector, args.source, output / 'preview', args.conf, args.iou,
                           args.max_frames, stage='int8_preview')
    emit('done', task='quantization', output=output, int8_model=int8,
         report=output/'quantization_report.json', frames=preview['frames'], detections=preview['detections'])


if __name__ == '__main__':
    raise SystemExit(run_worker(main))
