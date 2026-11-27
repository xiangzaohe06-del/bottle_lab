"""Meaningful regression: slicing retains original predictions, saves/reloads, trains loss."""
import tempfile
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import torch
from ultralytics import YOLO
from ultralytics.cfg import get_cfg
from bottle_transfer import bottle_model


def main():
    torch.set_num_threads(2)
    wrapper = YOLO(str(Path(__file__).resolve().parents[1] / 'yolo11n.pt'))
    original = wrapper.model.float().eval()
    reduced = bottle_model(original).eval()
    torch.manual_seed(42)
    x = torch.rand(1, 3, 160, 160)
    with torch.no_grad():
        before = original(x)[0]
        after = reduced(x)[0]
    expected = torch.cat((before[:, :4], before[:, 43:44]), dim=1)
    torch.testing.assert_close(after, expected, atol=2e-5, rtol=2e-5)
    assert after.shape[1] == 5 and reduced.names == {0: 'bottle'}
    # These are normal modules; no custom class needed to unpickle this checkpoint.
    wrapper.model = reduced
    with tempfile.TemporaryDirectory() as folder:
        checkpoint = Path(folder)/'bottle.pt'
        wrapper.save(str(checkpoint))
        loaded = YOLO(str(checkpoint)).model.float().eval()
        with torch.no_grad():
            restored = loaded(x)[0]
        assert restored.shape == after.shape and torch.isfinite(restored).all()
    reduced.train()
    reduced.args = get_cfg()
    for p in reduced.parameters():
        p.requires_grad_(True)
    batch = dict(img=torch.rand(2,3,160,160), batch_idx=torch.tensor([0.,1.]),
                 cls=torch.zeros(2,1), bboxes=torch.tensor([[.5,.5,.2,.4],[.4,.5,.1,.3]]))
    loss, components = reduced(batch)
    loss.sum().backward()
    assert torch.isfinite(loss).all() and torch.isfinite(components).all()
    assert reduced.model[-1].cv3[0][-1].weight.grad is not None
    print('PASS: original bottle outputs retained; single-class save/load; finite training loss and gradients')


if __name__ == '__main__':
    main()
