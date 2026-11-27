import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from labels import read_labels, write_labels, label_path
from training import validate_dataset, worker_args
from prepare_dataset import prepare
from PIL import Image


class CoreTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_roundtrip_and_empty(self):
        path = self.root / 'a.txt'
        boxes = [(10, 20, 30, 40), (90, 50, 10, 50)]
        write_labels(path, boxes, 100, 100)
        for actual, expected in zip(read_labels(path, 100, 100), boxes):
            for a, b in zip(actual, expected):
                self.assertAlmostEqual(a, b, places=5)
        write_labels(path, [], 100, 100)
        self.assertEqual(read_labels(path, 100, 100), [])

    def test_clip_and_reject(self):
        path = self.root / 'a.txt'
        write_labels(path, [(-10, -10, 30, 30)], 100, 100)
        self.assertEqual(read_labels(path, 100, 100), [(0, 0, 20, 20)])
        for line in ['1 .5 .5 .2 .2', '0 nan .5 .2 .2', '0 .9 .5 .8 .2', '0 .5 .5 0 .2', 'broken']:
            path.write_text(line)
            with self.assertRaises(ValueError):
                read_labels(path, 100, 100)

    def test_label_mapping(self):
        self.assertEqual(label_path(self.root / 'images/train/a.jpg'), self.root / 'labels/train/a.txt')
        self.assertEqual(label_path(self.root / 'a.jpg'), self.root / 'labels/a.txt')

    def synthetic_archive(self):
        path = self.root / 'coco128.zip'
        with zipfile.ZipFile(path, 'w') as z:
            for i in range(5):
                image = self.root / f'{i}.jpg'
                Image.new('RGB', (40, 30), (i * 40, 10, 20)).save(image)
                z.write(image, f'coco128/images/train2017/{i}.jpg')
                z.writestr(f'coco128/labels/train2017/{i}.txt', '39 .5 .5 .4 .4\n1 .5 .5 .2 .2\n')
        return path

    def test_filter_split_validate_and_no_overwrite(self):
        output = self.root / 'dataset'
        report = prepare(output, self.root / 'cache', archive=self.synthetic_archive())
        self.assertEqual((report['train'], report['val'], report['boxes']), (4, 1, 5))
        config, counts = validate_dataset(output / 'data.yaml')
        self.assertEqual(counts, {'train': 4, 'val': 1})
        self.assertEqual(config['path'], output.as_posix())
        for label in (output / 'labels').rglob('*.txt'):
            self.assertTrue(label.read_text().startswith('0 '))
        with self.assertRaises(ValueError):
            prepare(output, self.root / 'cache', archive=self.root / 'coco128.zip')
        train_image = next((output / 'images/train').glob('*.jpg'))
        val_image = next((output / 'images/val').glob('*.jpg'))
        val_image.write_bytes(train_image.read_bytes())
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            validate_dataset(output / 'data.yaml')

    def test_unsafe_zip(self):
        path = self.root / 'bad.zip'
        with zipfile.ZipFile(path, 'w') as z:
            z.writestr('../escape.txt', 'bad')
        with self.assertRaisesRegex(ValueError, 'Unsafe'):
            prepare(self.root / 'output', self.root / 'cache', archive=path)

    def test_arguments(self):
        args = worker_args('a b.yaml', 'yolo11n.pt', 1, 2, 320, 'cpu', 'my runs', 'trial')
        self.assertIn(str(Path('a b.yaml').resolve()), args)
        for size, name in [(321, 'ok'), (320, '../bad')]:
            with self.assertRaises(ValueError):
                worker_args('data.yaml', 'yolo11n.pt', 1, 2, size, 'cpu', 'runs', name)


if __name__ == '__main__':
    unittest.main()
