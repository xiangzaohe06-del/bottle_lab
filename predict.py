"""Minimal inference entry point."""
import argparse

if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--weights', required=True)
    p.add_argument('--source', required=True)
    p.add_argument('--device', default='cpu')
    p.add_argument('--project', default='runs/predict')
    a = p.parse_args()
    from ultralytics import YOLO
    YOLO(a.weights).predict(source=a.source, device=a.device, save=True,
                           save_txt=True, project=a.project, name='bottle', exist_ok=False)
