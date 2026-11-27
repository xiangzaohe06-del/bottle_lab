"""Image/video inference worker; publishes JSONL results consumed by Qt."""
import argparse
from pathlib import Path
from events import emit, run_worker, set_event_file, check_stop


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--weights', required=True)
    parser.add_argument('--source', required=True)
    parser.add_argument('--output', required=True)
    parser.add_argument('--imgsz', type=int, default=160)
    parser.add_argument('--device', default='cpu')
    parser.add_argument('--conf', type=float, default=.25)
    parser.add_argument('--iou', type=float, default=.45)
    parser.add_argument('--max-frames', type=int, default=300)
    parser.add_argument('--require-int8', action='store_true')
    args = parser.parse_args()
    weights, output = Path(args.weights).resolve(), Path(args.output).resolve()
    if not weights.is_file() or weights.suffix.lower() not in {'.pt', '.onnx'}:
        raise ValueError('Select an existing .pt or .onnx model')
    if not (0 < args.conf <= 1 and 0 < args.iou <= 1 and args.max_frames > 0 and args.imgsz >= 32 and args.imgsz % 32 == 0):
        raise ValueError('Invalid confidence, IoU, frame limit or image size')
    if args.require_int8 and weights.suffix.lower() != '.onnx':
        raise ValueError('INT8 inference requires a quantized ONNX model')
    output.mkdir(parents=True, exist_ok=False)
    set_event_file(output / 'events.jsonl')
    emit('started', task='inference', output=output, weights=weights)
    from vision_runtime import OnnxDetector, PtDetector, infer_stream
    check_stop()
    detector = OnnxDetector(weights, args.require_int8) if weights.suffix.lower() == '.onnx' else PtDetector(weights, args.imgsz, args.device)
    emit('model_loaded', backend='ONNX Runtime CPU' if weights.suffix.lower() == '.onnx' else 'PyTorch',
         int8=args.require_int8, names=detector.names,
         input_shape=[1, 3, detector.height, detector.width] if isinstance(detector, OnnxDetector) else args.imgsz)
    result = infer_stream(detector, args.source, output, args.conf, args.iou, args.max_frames)
    emit('done', task='inference', output=output, results=output/'results.json',
         frames=result['frames'], detections=result['detections'], mean_inference_ms=result['mean_inference_ms'])


if __name__ == '__main__':
    raise SystemExit(run_worker(main))
