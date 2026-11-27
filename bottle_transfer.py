"""Preserve the COCO bottle classifier when fine-tuning a single-class YOLO11.

Uses installed Ultralytics 8.3.221 APIs. Checkpoints contain standard Ultralytics
modules, not this trainer class, and remain usable by the existing PT/ONNX UI.
"""
from copy import deepcopy
import torch
from ultralytics.models.yolo.detect.train import DetectionTrainer


def bottle_model(source):
    model = deepcopy(source).float().cpu()
    head = model.model[-1]
    names = model.names
    names = dict(enumerate(names)) if isinstance(names, list) else names
    matches = [int(k) for k, v in names.items() if v == 'bottle']
    if len(matches) != 1 or getattr(head, 'end2end', False):
        raise ValueError('Use a YOLO11 detection model with exactly one bottle class')
    index = matches[0]
    if head.nc != 1:
        # Keep every preceding feature channel. Rebuilding nc=1 from YAML would
        # shrink intermediate classification channels (80 -> 64) and lose weights.
        for branch in head.cv3:
            old = branch[-1]
            if not isinstance(old, torch.nn.Conv2d) or old.out_channels != head.nc:
                raise ValueError('Unsupported classification head layout')
            new = torch.nn.Conv2d(old.in_channels, 1, old.kernel_size, old.stride,
                                 old.padding, old.dilation, old.groups, old.bias is not None)
            with torch.no_grad():
                new.weight.copy_(old.weight[index:index+1])
                if old.bias is not None:
                    new.bias.copy_(old.bias[index:index+1])
            branch[-1] = new
        head.nc = 1
        head.no = 4 * head.reg_max + 1
    model.nc = 1
    model.names = {0: 'bottle'}
    model.yaml = deepcopy(model.yaml)
    model.yaml['nc'] = 1
    return model


class BottleTransferTrainer(DetectionTrainer):
    def get_model(self, cfg=None, weights=None, verbose=True):
        if self.data['names'] not in ({0: 'bottle'}, ['bottle']):
            raise ValueError('Bottle-transfer preset requires a bottle-only dataset')
        if not isinstance(weights, torch.nn.Module):
            raise ValueError('Bottle-transfer preset requires existing pretrained .pt weights')
        return bottle_model(weights)
