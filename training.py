"""Dataset validation and safe argument construction shared by GUI and worker."""
import json
from pathlib import Path
import yaml
from PIL import Image
from labels import read_labels


def validate_dataset(config):
    config = Path(config).resolve()
    data = yaml.safe_load(config.read_text(encoding='utf-8-sig'))
    if not isinstance(data, dict) or data.get('names') not in ({0: 'bottle'}, ['bottle']):
        raise ValueError('names must contain only 0: bottle')
    base = Path(data.get('path', '.'))
    base = base.resolve() if base.is_absolute() else (config.parent / base).resolve()
    seen, counts = set(), {}
    import hashlib
    for split in ('train', 'val'):
        value = data.get(split)
        if not isinstance(value, str):
            raise ValueError(f'{split} must be an image directory')
        folder = (base / value).resolve()
        images = sorted(p for p in folder.iterdir() if p.suffix.lower() in {'.jpg', '.jpeg', '.png', '.bmp'})
        if not images:
            raise ValueError(f'Empty split: {folder}')
        if len({p.stem for p in images}) != len(images):
            raise ValueError(f'Duplicate image stems in {split}; rename images to avoid label collisions')
        boxes = 0
        from labels import label_path
        for image in images:
            digest = hashlib.sha256(image.read_bytes()).hexdigest()
            if digest in seen:
                raise ValueError('Duplicate image content in dataset (including train/val leakage)')
            seen.add(digest)
            label = label_path(image)
            if not label.exists():
                raise ValueError(f'Missing label (use empty file for negative image): {label}')
            with Image.open(image) as im:
                im.verify()
            with Image.open(image) as im:
                actual_boxes = read_labels(label, *im.size)
                annotation = image.with_suffix('.json')
                if annotation.exists():
                    from labelme_bridge import json_boxes
                    expected = json_boxes(json.loads(annotation.read_text(encoding='utf-8-sig')), image, im.size)
                    actual = sorted(actual_boxes)
                    expected = sorted(expected)
                    if len(actual) != len(expected) or any(abs(a-b) > 1e-4 for x, y in zip(actual, expected) for a, b in zip(x, y)):
                        raise ValueError(f'LabelMe JSON changed: sync JSON -> YOLO first: {annotation}')
                boxes += len(actual_boxes)
        if not boxes:
            raise ValueError(f'{split} contains no bottle boxes')
        counts[split] = len(images)
    normalized = {'path': base.as_posix(), 'train': data['train'], 'val': data['val'], 'names': {0: 'bottle'}}
    return normalized, counts


def worker_args(data, model, epochs, batch, imgsz, device, project, name):
    if epochs < 1 or batch < 1 or imgsz < 32 or imgsz % 32:
        raise ValueError('epochs/batch >= 1; imgsz >= 32 and divisible by 32')
    if device != 'cpu' and not device.isdigit():
        raise ValueError('device must be cpu or GPU index, e.g. 0')
    if not name or any(c not in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-' for c in name):
        raise ValueError('Run name: use letters, digits, underscore or hyphen')
    model = str(model).strip()
    if model != 'yolo11n.pt' and not (Path(model).is_file() and Path(model).suffix == '.pt'):
        raise ValueError('Use yolo11n.pt or an existing .pt weights file')
    return ['--data', str(Path(data).resolve()), '--model', model,
            '--epochs', str(epochs), '--batch', str(batch), '--imgsz', str(imgsz),
            '--device', device, '--project', str(Path(project).resolve()), '--name', name]
