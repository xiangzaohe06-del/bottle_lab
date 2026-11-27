"""One training job per process, invoked by QProcess (also usable from terminal)."""
import argparse
import json
from pathlib import Path
import yaml
from training import validate_dataset, worker_args
from events import emit, run_worker, set_event_file, check_stop


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--data', required=True)
    p.add_argument('--model', default='yolo11n.pt')
    p.add_argument('--epochs', type=int, default=1)
    p.add_argument('--batch', type=int, default=2)
    p.add_argument('--imgsz', type=int, default=320)
    p.add_argument('--device', default='cpu')
    p.add_argument('--project', default='runs')
    p.add_argument('--name', default='bottle')
    p.add_argument('--preset', choices=['bottle-transfer', 'standard'], default='bottle-transfer')
    p.add_argument('--lr0', type=float, default=0.0001)
    p.add_argument('--freeze', type=int, default=10)
    a = p.parse_args()
    if not 0 < a.lr0 < 1 or not 0 <= a.freeze <= 22:
        p.error('lr0 must be between 0 and 1; freeze must be between 0 and 22')
    worker_args(a.data, a.model, a.epochs, a.batch, a.imgsz, a.device, a.project, a.name)
    data, counts = validate_dataset(a.data)
    run = Path(a.project).resolve() / a.name
    run.mkdir(parents=True, exist_ok=False)
    set_event_file(run / 'events.jsonl')
    emit('started', task='training', output=run, epochs=a.epochs, counts=counts)
    (run / 'dataset.resolved.yaml').write_text(yaml.safe_dump(data, allow_unicode=True), encoding='utf-8')
    (run / 'request.json').write_text(json.dumps(vars(a), indent=2), encoding='utf-8')
    print(f'Dataset checked: {counts}; output: {run}', flush=True)
    emit('progress', stage='model_load', current=0, total=1, message='Loading YOLO / PyTorch')
    from ultralytics import YOLO
    model = YOLO(a.model)
    options = {}
    if a.preset == 'bottle-transfer':
        from bottle_transfer import BottleTransferTrainer
        options = dict(trainer=BottleTransferTrainer, optimizer='AdamW', lr0=a.lr0,
                       freeze=a.freeze, warmup_epochs=1.0, mosaic=0.0,
                       mixup=0.0, scale=0.2, translate=0.05, patience=5)
        emit('progress', stage='transfer', current=1, total=1,
             message='Preserving pretrained bottle classifier; low-LR fine-tuning with backbone freeze')
    batches = {'current': 0}

    def epoch_start(trainer):
        check_stop()
        batches['current'] = 0
        emit('train_epoch_start', epoch=trainer.epoch+1, epochs=trainer.epochs)

    def batch_end(trainer):
        check_stop()
        batches['current'] += 1
        values = trainer.loss_items.detach().cpu().tolist()
        if not isinstance(values, list):
            values = [values]
        emit('train_batch', epoch=trainer.epoch+1, epochs=trainer.epochs,
             batch=batches['current'], batches=len(trainer.train_loader),
             losses=dict(zip(trainer.loss_names, values)))

    def epoch_end(trainer):
        check_stop()
        emit('train_epoch', epoch=trainer.epoch+1, epochs=trainer.epochs,
             metrics=trainer.metrics, results_csv=Path(trainer.save_dir)/'results.csv')

    model.add_callback('on_train_epoch_start', epoch_start)
    model.add_callback('on_train_batch_end', batch_end)
    model.add_callback('on_fit_epoch_end', epoch_end)
    model.train(data=str(run / 'dataset.resolved.yaml'), epochs=a.epochs,
                batch=a.batch, imgsz=a.imgsz, device=a.device, workers=0,
                project=str(run.parent), name=run.name, exist_ok=True, seed=42,
                plots=True, **options)
    print(f'TRAINING_COMPLETED: {run}', flush=True)
    check_stop()
    emit('done', task='training', output=run, best=run/'weights/best.pt', last=run/'weights/last.pt',
         results_csv=run/'results.csv', image=run/'results.png')


if __name__ == '__main__':
    raise SystemExit(run_worker(main))
