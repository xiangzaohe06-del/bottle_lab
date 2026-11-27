"""File-format bridge; LabelMe itself runs through its public command line."""
import argparse
from datetime import datetime
import json
import math
from pathlib import Path
import shutil
import uuid
from PIL import Image
from labels import label_path, read_labels

EXTENSIONS = {'.jpg', '.jpeg', '.png', '.bmp'}


def images_in(folder):
    folder = Path(folder).resolve()
    if not folder.is_dir():
        raise ValueError(f'Image directory does not exist: {folder}')
    images = sorted(p for p in folder.iterdir() if p.is_file() and p.suffix.lower() in EXTENSIONS)
    if not images:
        raise ValueError('No supported images')
    stems = [p.stem.casefold() for p in images]
    if len(stems) != len(set(stems)):
        raise ValueError('Duplicate image stems; rename images before annotation')
    return images


def image_size(image):
    with Image.open(image) as im:
        im.verify()
    with Image.open(image) as im:
        return im.size


def atomic_text(path, text):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_name(path.name + '.' + uuid.uuid4().hex + '.tmp')
    try:
        temp.write_text(text, encoding='utf-8')
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


def json_boxes(document, image, size):
    if not isinstance(document, dict) or not isinstance(document.get('shapes'), list):
        raise ValueError('LabelMe JSON must contain a shapes list')
    width, height = size
    if document.get('imageWidth') != width or document.get('imageHeight') != height:
        raise ValueError(f'{image.name}: JSON dimensions do not match image')
    image_path = document.get('imagePath')
    if not isinstance(image_path, str) or Path(image_path.replace('\\', '/')).name.casefold() != image.name.casefold():
        raise ValueError(f'{image.name}: JSON imagePath does not match image')
    boxes = []
    for index, shape in enumerate(document['shapes'], 1):
        if not isinstance(shape, dict) or shape.get('label') != 'bottle':
            raise ValueError(f'{image.name}: shape {index}: only bottle is supported')
        kind, points = shape.get('shape_type'), shape.get('points')
        if kind not in {'rectangle', 'polygon'}:
            raise ValueError(f'{image.name}: shape {index}: use rectangle or polygon')
        if not isinstance(points, list) or (len(points) != 2 if kind == 'rectangle' else len(points) < 3):
            raise ValueError(f'{image.name}: shape {index}: invalid points')
        for point in points:
            if (not isinstance(point, list) or len(point) != 2 or
                not all(isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) for v in point)):
                raise ValueError(f'{image.name}: shape {index}: non-finite/invalid point')
        x1 = max(0, min(p[0] for p in points))
        y1 = max(0, min(p[1] for p in points))
        x2 = min(width, max(p[0] for p in points))
        y2 = min(height, max(p[1] for p in points))
        if x2 <= x1 or y2 <= y1:
            raise ValueError(f'{image.name}: shape {index}: empty/outside box')
        boxes.append((x1, y1, x2-x1, y2-y1))
    return boxes


def yolo_text(boxes, size):
    width, height = size
    return ''.join(f'0 {(x+w/2)/width:.8f} {(y+h/2)/height:.8f} {w/width:.8f} {h/height:.8f}\n'
                   for x, y, w, h in boxes)


def seed(folder):
    """Migrate existing YOLO boxes; images without labels stay unannotated."""
    images = images_in(folder)
    plans, existing, skipped = [], 0, 0
    for image in images:
        destination = image.with_suffix('.json')
        if destination.exists():
            existing += 1
            continue  # LabelMe JSON is authoritative; never overwrite it.
        label = label_path(image)
        if not label.exists():
            skipped += 1
            continue
        size = image_size(image)
        boxes = read_labels(label, *size)
        document = {'version': '7.8.1', 'flags': {},
                    'shapes': [{'label': 'bottle', 'points': [[x, y], [x+w, y+h]],
                                'group_id': None, 'description': '', 'shape_type': 'rectangle', 'flags': {}}
                               for x, y, w, h in boxes],
                    'imagePath': image.name, 'imageData': None,
                    'imageWidth': size[0], 'imageHeight': size[1]}
        plans.append((destination, json.dumps(document, ensure_ascii=False, indent=2) + '\n'))
    for path, text in plans:
        atomic_text(path, text)
    return {'action': 'seed', 'images': len(images), 'created': len(plans), 'existing': existing, 'skipped': skipped}


def sync(folder):
    """Validate every JSON before writing; missing JSON never erases labels."""
    images = images_in(folder)
    plans, skipped, total_boxes = [], 0, 0
    for image in images:
        source = image.with_suffix('.json')
        if not source.exists():
            skipped += 1
            continue
        try:
            document = json.loads(source.read_text(encoding='utf-8-sig'))
            size = image_size(image)
            boxes = json_boxes(document, image, size)
        except (ValueError, OSError) as error:
            raise ValueError(f'{source.name}: {error}') from error
        total_boxes += len(boxes)
        plans.append((label_path(image), yolo_text(boxes, size)))
    token = datetime.now().strftime('%Y%m%d_%H%M%S') + '_' + uuid.uuid4().hex[:8]
    written, backups = 0, []
    for target, text in plans:
        if target.exists() and target.read_text(encoding='utf-8-sig') == text:
            continue
        if target.exists():
            backup = target.parent / '.labelme_backups' / token / target.name
            backup.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(target, backup)
            backups.append(str(backup))
        atomic_text(target, text)
        written += 1
    for directory in {target.parent for target, _ in plans}:
        atomic_text(directory / 'classes.txt', 'bottle\n')
    return {'action': 'sync', 'images': len(images), 'converted': len(plans), 'written': written,
            'skipped': skipped, 'boxes': total_boxes, 'backups': backups}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['seed', 'sync'])
    parser.add_argument('--images', required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(seed(args.images) if args.action == 'seed' else sync(args.images), ensure_ascii=False))
    except (ValueError, OSError) as error:
        parser.exit(1, f'LabelMe bridge error: {error}\n')
