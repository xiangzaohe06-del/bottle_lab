"""Download COCO128 and extract bottle (COCO class 39) as class 0."""
import argparse
import hashlib
import json
import random
import shutil
import urllib.request
import zipfile
from pathlib import Path

URL = 'https://github.com/ultralytics/assets/releases/download/v0.0.0/coco128.zip'


def prepare(output, cache, limit=24, seed=42, archive=None):
    output, cache = Path(output).resolve(), Path(cache).resolve()
    if (output / 'data.yaml').exists() or (output.exists() and any(output.iterdir())):
        raise ValueError('Output must be empty; choose another --output to preserve your labels')
    cache.mkdir(parents=True, exist_ok=True)
    archive = Path(archive).resolve() if archive else cache / 'coco128.zip'
    if not archive.exists():
        temp = archive.with_suffix('.zip.part')
        with urllib.request.urlopen(URL, timeout=90) as response, temp.open('wb') as target:
            shutil.copyfileobj(response, target)
        temp.replace(archive)
    source = cache / 'source'
    source.mkdir(exist_ok=True)
    with zipfile.ZipFile(archive) as z:
        for entry in z.infolist():
            destination = (source / entry.filename).resolve()
            if not destination.is_relative_to(source):
                raise ValueError('Unsafe ZIP entry')
        z.extractall(source)
    root = source / 'coco128'
    selected = []
    for label in sorted((root / 'labels/train2017').glob('*.txt')):
        rows = []
        for row in label.read_text().splitlines():
            fields = row.split()
            if fields and fields[0] == '39':
                if len(fields) != 5:
                    raise ValueError(f'Invalid source label: {label}')
                rows.append('0 ' + ' '.join(fields[1:]))
        image = root / 'images/train2017' / (label.stem + '.jpg')
        if rows and image.exists():
            selected.append((image, rows))
    random.Random(seed).shuffle(selected)
    selected = selected[:limit]
    if len(selected) < 2:
        raise ValueError('At least two bottle images required')
    nval = max(1, round(len(selected) * 0.2))
    records = []
    for i, (image, rows) in enumerate(selected):
        split = 'val' if i < nval else 'train'
        images, labels = output / 'images' / split, output / 'labels' / split
        images.mkdir(parents=True, exist_ok=True)
        labels.mkdir(parents=True, exist_ok=True)
        shutil.copy2(image, images / image.name)
        (labels / (image.stem + '.txt')).write_text('\n'.join(rows) + '\n', encoding='utf-8')
        records.append({'image': image.name, 'split': split, 'boxes': len(rows)})
    # Relative to data.yaml, portable when the whole project is moved.
    (output / 'data.yaml').write_text('path: .\ntrain: images/train\nval: images/val\nnames:\n  0: bottle\n', encoding='utf-8')
    (output / 'classes.txt').write_text('bottle\n', encoding='utf-8')
    report = {'source': URL, 'sha256': hashlib.sha256(archive.read_bytes()).hexdigest(),
              'seed': seed, 'source_class': 39, 'target_class': 0, 'records': records,
              'train': len(selected) - nval, 'val': nval,
              'boxes': sum(len(rows) for _, rows in selected)}
    (output / 'manifest.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output', default='datasets/bottle')
    p.add_argument('--cache', default='cache')
    p.add_argument('--limit', type=int, default=24)
    p.add_argument('--seed', type=int, default=42)
    p.add_argument('--archive', help='Existing coco128.zip for offline preparation')
    args = p.parse_args()
    if args.limit < 2:
        p.error('--limit must be >= 2')
    print(json.dumps(prepare(args.output, args.cache, args.limit, args.seed, args.archive), indent=2))
