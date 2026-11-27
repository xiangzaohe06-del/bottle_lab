"""Compare old/new weights with the same validation settings; test only final model.

Reported fixed-threshold P/R uses greedy confidence-ordered IoU>=0.5 matching.
Ultralytics mAP is measured separately at conf=.001 over IoU .50:.95.
"""
import argparse
import json
from pathlib import Path
import numpy as np
import yaml
from PIL import Image
from ultralytics import YOLO


def fixed_threshold(model, folder):
    tp = fp = fn = count = 0
    for r in model.predict(str(folder), imgsz=640, device='cpu', conf=.25, iou=.45, verbose=False, stream=True):
        image = Path(r.path)
        with Image.open(image) as im:
            w, h = im.size
        label = image.parents[2]/'labels'/image.parent.name/(image.stem+'.txt')
        boxes = []
        for line in label.read_text().splitlines():
            cls, cx, cy, bw, bh = map(float, line.split())
            assert cls == 0
            boxes.append([(cx-bw/2)*w, (cy-bh/2)*h, (cx+bw/2)*w, (cy+bh/2)*h])
        gt = np.array(boxes).reshape(-1, 4)
        matched = set()
        pred = r.boxes.xyxy.cpu().numpy()
        scores = r.boxes.conf.cpu().numpy()
        for idx in np.argsort(-scores):
            p = pred[idx]
            intersection = np.maximum(0, np.minimum(gt[:,2:],p[2:])-np.maximum(gt[:,:2],p[:2])).prod(axis=1)
            areas = np.maximum(0, gt[:,2:]-gt[:,:2]).prod(axis=1)
            ious = intersection / np.maximum(areas + np.maximum(0,p[2:]-p[:2]).prod()-intersection, 1e-9)
            candidates = [i for i in np.argsort(-ious) if i not in matched and ious[i] >= .5]
            if candidates:
                tp += 1
                matched.add(candidates[0])
            else:
                fp += 1
        fn += len(gt)-len(matched)
        count += 1
    return dict(images=count, tp=tp, fp=fp, fn=fn, detections=tp+fp,
                precision=tp/max(tp+fp,1), recall=tp/max(tp+fn,1), confidence=.25, match_iou=.5, nms_iou=.45)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--root', required=True)
    parser.add_argument('--old', required=True)
    parser.add_argument('--new', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    root, output = Path(args.root).resolve(), Path(args.output).resolve()
    output.mkdir(parents=True, exist_ok=False)
    data = root/'datasets/bottle_coco300'
    config = output/'dataset.yaml'
    config.write_text(yaml.safe_dump(dict(path=str(data), train='images/train', val='images/val', test='images/test', names={0:'bottle'})), encoding='utf-8')
    report = {'settings': dict(imgsz=640, batch=4, device='cpu', map_conf=.001, map_nms_iou=.7),
              'notes': ['Validation is for model comparison; final test is not used to tune training.',
                        'Small COCO subset; no claim about new camera scenes or statistical significance.']}
    for name, weights in [('old', args.old), ('new', args.new)]:
        model = YOLO(weights)
        metric = model.val(data=str(config), imgsz=640, batch=4, device='cpu', conf=.001, iou=.7,
                           workers=0, plots=True, project=str(output), name=name+'_val', exist_ok=False, verbose=False)
        report[name] = {'weights': str(Path(weights).resolve()), 'validation': metric.results_dict,
                        'validation_conf025': fixed_threshold(model, data/'images/val')}
        if name == 'new':
            report[name]['test_conf025'] = fixed_threshold(model, data/'images/test')
        (output/'comparison.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
        print('EVALUATION', name, json.dumps(report[name]), flush=True)


if __name__ == '__main__':
    main()
