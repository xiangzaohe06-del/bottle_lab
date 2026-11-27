import json
import math
import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PIL import Image
from labelme_bridge import seed, sync
from labels import label_path, read_labels, write_labels


class LabelmeBridgeTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.images = self.root / 'images/train'
        self.images.mkdir(parents=True)
        self.image = self.images / 'a.png'
        Image.new('RGB', (100, 80), 'white').save(self.image)
        self.json = self.image.with_suffix('.json')

    def tearDown(self):
        self.temp.cleanup()

    def document(self, shapes=None):
        return {'imagePath': self.image.name, 'imageWidth': 100, 'imageHeight': 80,
                'shapes': shapes if shapes is not None else [{'label': 'bottle', 'shape_type': 'rectangle',
                                                             'points': [[10, 20], [40, 60]]}]}

    def save_json(self, document):
        self.json.write_text(json.dumps(document), encoding='utf-8')

    def test_seed_migrates_and_never_overwrites_json(self):
        write_labels(label_path(self.image), [(10, 20, 30, 40)], 100, 80)
        report = seed(self.images)
        self.assertEqual(report['created'], 1)
        self.assertEqual(json.loads(self.json.read_text())['shapes'][0]['points'], [[10, 20], [40, 60]])
        self.json.write_text('original manual JSON')
        self.assertEqual(seed(self.images)['existing'], 1)
        self.assertEqual(self.json.read_text(), 'original manual JSON')

    def test_sync_rectangle_backup_and_repeat(self):
        write_labels(label_path(self.image), [(0, 0, 5, 5)], 100, 80)
        previous = label_path(self.image).read_bytes()
        self.save_json(self.document())
        report = sync(self.images)
        self.assertEqual((report['converted'], report['boxes'], report['written']), (1, 1, 1))
        self.assertEqual(read_labels(label_path(self.image), 100, 80), [(10, 20, 30, 40)])
        self.assertEqual(Path(report['backups'][0]).read_bytes(), previous)
        self.assertEqual(sync(self.images)['written'], 0)

    def test_missing_json_preserves_existing_yolo(self):
        write_labels(label_path(self.image), [(1, 2, 3, 4)], 100, 80)
        previous = label_path(self.image).read_bytes()
        self.assertEqual(sync(self.images)['skipped'], 1)
        self.assertEqual(label_path(self.image).read_bytes(), previous)

    def test_empty_json_is_explicit_negative(self):
        self.save_json(self.document([]))
        self.assertEqual(sync(self.images)['boxes'], 0)
        self.assertEqual(label_path(self.image).read_text(), '')

    def test_polygon_enclosing_box_and_clipping(self):
        self.save_json(self.document([{'label': 'bottle', 'shape_type': 'polygon',
                                     'points': [[-10, 20], [40, 90], [80, 30]]}]))
        sync(self.images)
        self.assertEqual(read_labels(label_path(self.image), 100, 80), [(0, 20, 80, 60)])

    def test_invalid_json_does_not_replace_any_label(self):
        second = self.images / 'b.png'
        Image.new('RGB', (100, 80), 'blue').save(second)
        write_labels(label_path(self.image), [(1, 2, 3, 4)], 100, 80)
        previous = label_path(self.image).read_bytes()
        self.save_json(self.document())
        second.with_suffix('.json').write_text('{invalid')
        with self.assertRaises(ValueError):
            sync(self.images)
        self.assertEqual(label_path(self.image).read_bytes(), previous)

    def test_reject_wrong_class_dimensions_and_shapes(self):
        cases = []
        wrong_class = self.document(); wrong_class['shapes'][0]['label'] = 'cup'; cases.append(wrong_class)
        wrong_size = self.document(); wrong_size['imageWidth'] = 20; cases.append(wrong_size)
        no_shapes = self.document(); del no_shapes['shapes']; cases.append(no_shapes)
        nan = self.document(); nan['shapes'][0]['points'][0][0] = math.nan; cases.append(nan)
        wrong_file = self.document(); wrong_file['imagePath'] = 'other.png'; cases.append(wrong_file)
        line = self.document(); line['shapes'][0]['shape_type'] = 'line'; cases.append(line)
        for document in cases:
            with self.subTest(document=document):
                self.save_json(document)
                with self.assertRaises(ValueError):
                    sync(self.images)
                self.assertFalse(label_path(self.image).exists())

    def test_duplicate_stems_rejected(self):
        Image.new('RGB', (100, 80)).save(self.images / 'a.jpg')
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            seed(self.images)

    def test_training_rejects_unsynced_json(self):
        from training import validate_dataset
        val = self.root / 'images/val/b.png'
        val.parent.mkdir()
        Image.new('RGB', (100, 80), 'blue').save(val)
        write_labels(label_path(val), [(1, 2, 3, 4)], 100, 80)
        write_labels(label_path(self.image), [(1, 2, 3, 4)], 100, 80)
        self.save_json(self.document())
        config = self.root / 'data.yaml'
        config.write_text('path: .\ntrain: images/train\nval: images/val\nnames: {0: bottle}\n')
        with self.assertRaisesRegex(ValueError, 'sync JSON'):
            validate_dataset(config)
        sync(self.images)
        self.assertEqual(validate_dataset(config)[1], {'train': 1, 'val': 1})


if __name__ == '__main__':
    unittest.main()
