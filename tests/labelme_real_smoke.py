"""Optional real LabelMe 7.8.1 widget test, separate from fast unit tests.
Only this pinned-version test uses private UI internals. Product integration uses
the public `python -m labelme` CLI and reads JSON without importing LabelMe.
"""
import os
os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
os.environ.setdefault('PYTHONUTF8', '1')
import json
from pathlib import Path
import shutil
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PySide6.QtCore import Qt, QPoint, QPointF, QTimer
from PySide6.QtGui import QFont, QFontDatabase
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication
from labelme import __version__
from labelme._app import MainWindow
from labelme_bridge import sync
from labels import read_labels, label_path

ROOT = Path(__file__).resolve().parents[1]
EVIDENCE = ROOT / 'evidence'
EVIDENCE.mkdir(exist_ok=True)
app = QApplication([])
font_id = QFontDatabase.addApplicationFont(os.environ.get('WINDIR', 'C:/Windows') + '/Fonts/msyh.ttc')
families = QFontDatabase.applicationFontFamilies(font_id)
if families:
    app.setFont(QFont(families[0], 10))

with tempfile.TemporaryDirectory() as temporary:
    folder = Path(temporary)
    source = ROOT / 'datasets/bottle/images/train/000000000142.jpg'
    image = folder / source.name
    shutil.copy2(source, image)
    window = MainWindow(config_file=ROOT / 'labelme_config.yaml',
                        file_or_dir=str(image), output_dir=str(folder))
    window.resize(1180, 800)
    window.show()
    QTest.qWait(300)
    canvas = window._canvas_widgets.canvas
    assert not canvas.pixmap.isNull(), 'LabelMe did not load the image'
    assert not canvas.shapes, 'New image unexpectedly had annotations'
    window._switch_canvas_mode(edit=False, create_mode='rectangle')
    # Reproduce one known COCO box on a temporary copy; not new ground truth.
    x, y, width, height = read_labels(label_path(source), canvas.pixmap.width(), canvas.pixmap.height())[0]
    start = canvas.transform_image_point_to_widget(QPointF(x, y)).toPoint()
    end = canvas.transform_image_point_to_widget(QPointF(x+width, y+height)).toPoint()

    def accept_label():
        dialog = window._label_dialog
        dialog.edit.setText('bottle')
        QTest.keyClick(dialog.edit, Qt.Key.Key_Return)

    QTest.mouseClick(canvas, Qt.MouseButton.LeftButton, pos=start)
    QTest.mouseMove(canvas, end, delay=30)
    QTimer.singleShot(20, accept_label)
    QTest.mouseClick(canvas, Qt.MouseButton.LeftButton, pos=end)
    app.processEvents()
    assert len(canvas.shapes) == 1, f'Actual LabelMe canvas has {len(canvas.shapes)} shapes'
    destination = image.with_suffix('.json')
    assert window.save_labels(label_path=str(destination)), 'LabelMe save failed'
    document = json.loads(destination.read_text(encoding='utf-8'))
    assert document['shapes'][0]['label'] == 'bottle'
    assert document['shapes'][0]['shape_type'] == 'rectangle'
    export = sync(folder)
    boxes = read_labels(label_path(image), canvas.pixmap.width(), canvas.pixmap.height())
    assert len(boxes) == 1 and export['boxes'] == 1
    shutil.copy2(destination, EVIDENCE / 'labelme_actual_saved.json')
    shutil.copy2(label_path(image), EVIDENCE / 'labelme_actual_yolo.txt')
    window.grab().save(str(EVIDENCE / 'labelme_actual.png'))
    window.close()
    app.processEvents()

    reopened = MainWindow(config_file=ROOT / 'labelme_config.yaml',
                          file_or_dir=str(image), output_dir=str(folder))
    reopened.show()
    QTest.qWait(100)
    assert len(reopened._canvas_widgets.canvas.shapes) == 1, 'LabelMe JSON did not reload'
    assert reopened._canvas_widgets.canvas.shapes[0].label == 'bottle'
    edit_canvas = reopened._canvas_widgets.canvas
    edit_canvas.set_editing(value=True)
    original_points = [(float(p[0]), float(p[1])) for p in edit_canvas.shapes[0].points]
    center = QPointF(sum(p[0] for p in original_points)/2, sum(p[1] for p in original_points)/2)
    position = edit_canvas.transform_image_point_to_widget(center).toPoint()
    QTest.mouseMove(edit_canvas, position, delay=20)
    QTest.mousePress(edit_canvas, Qt.MouseButton.LeftButton, pos=position)
    QTest.mouseMove(edit_canvas, position + QPoint(5, 5), delay=30)
    QTest.mouseRelease(edit_canvas, Qt.MouseButton.LeftButton,
                       pos=position + QPoint(5, 5))
    moved_points = [(float(p[0]), float(p[1])) for p in edit_canvas.shapes[0].points]
    assert moved_points != original_points, 'Real LabelMe mouse drag did not move the box'
    edit_canvas.select_shapes(shapes=[edit_canvas.shapes[0]])
    reopened.delete_selected_shapes()
    assert not edit_canvas.shapes, 'Real LabelMe delete did not remove the box'
    assert reopened.save_labels(label_path=str(destination))
    assert sync(folder)['boxes'] == 0
    assert label_path(image).read_text() == ''
    reopened.close()
    app.processEvents()
    report = {'labelme_version': __version__, 'real_widget_mouse_events': True,
              'image_loaded': True, 'rectangle_created': True, 'json_saved': True,
              'json_reloaded': True, 'box_moved': True, 'box_deleted': True,
              'empty_label_exported_after_delete': True, 'yolo_export_boxes': len(boxes),
              'points': document['shapes'][0]['points'],
              'note': 'Automated Qt widget test, not manual human annotation or accuracy evaluation'}
    (EVIDENCE / 'labelme_actual.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False), flush=True)
