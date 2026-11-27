"""Strict single-class YOLO label I/O, independent of Qt."""
import math
from pathlib import Path


def read_labels(path, width, height):
    if width <= 0 or height <= 0:
        raise ValueError('Invalid image dimensions')
    path = Path(path)
    if not path.exists():
        return []
    boxes = []
    for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
        if not line.strip():
            continue
        values = line.split()
        try:
            if len(values) != 5 or values[0] != '0':
                raise ValueError()
            cx, cy, w, h = map(float, values[1:])
            if not all(math.isfinite(v) for v in (cx, cy, w, h)):
                raise ValueError()
            if not (0 < w <= 1 and 0 < h <= 1):
                raise ValueError()
            x, y = cx - w / 2, cy - h / 2
            if min(x, y) < -1e-6 or x + w > 1.000001 or y + h > 1.000001:
                raise ValueError()
            boxes.append((max(0, x) * width, max(0, y) * height,
                          min(w, 1 - max(0, x)) * width,
                          min(h, 1 - max(0, y)) * height))
        except ValueError:
            raise ValueError(f'{path.name}:{number}: invalid single-class YOLO label') from None
    return boxes


def write_labels(path, boxes, width, height):
    if width <= 0 or height <= 0:
        raise ValueError('Invalid image dimensions')
    lines = []
    for x, y, w, h in boxes:
        if not all(math.isfinite(v) for v in (x, y, w, h)):
            raise ValueError('Non-finite box')
        x1, y1 = max(0, x), max(0, y)
        x2, y2 = min(width, x + w), min(height, y + h)
        if w <= 0 or h <= 0 or x2 <= x1 or y2 <= y1:
            raise ValueError('Empty box')
        lines.append(f'0 {(x1+x2)/2/width:.8f} {(y1+y2)/2/height:.8f} '
                     f'{(x2-x1)/width:.8f} {(y2-y1)/height:.8f}')
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix('.txt.tmp')
    temp.write_text('\n'.join(lines) + ('\n' if lines else ''), encoding='utf-8')
    temp.replace(path)


def label_path(image):
    image = Path(image)
    # Standard dataset/images/train/a.jpg -> dataset/labels/train/a.txt
    for parent in image.parents:
        if parent.name == 'images':
            return parent.parent / 'labels' / image.relative_to(parent).with_suffix('.txt')
    return image.parent / 'labels' / (image.stem + '.txt')
