# Bottle Lab：瓶子目标检测桌面系统

## 项目简介

Bottle Lab 是一个用于学习目标检测完整流程的桌面项目，以 bottle（瓶子）为唯一检测类别，将图片标注、模型训练、普通推理、模型量化与量化后推理整合到 Qt 图形界面中。

项目使用 C++17 和 Qt 6 Widgets 开发主界面，使用 Python 完成深度学习任务。C++ 通过 QProcess 启动 Python 工作进程，接收事件与日志，在界面上实时更新进度、指标、检测图片和结果表格。

本项目面向课堂实验和学习演示，不承诺工业部署效果或特定检测精度。

## 核心功能

| 功能页面 | 用户可以做什么 | 主要输出 |
|---|---|---|
| LabelMe 标注 | 导入图片目录、启动官方 LabelMe、保存后同步标签、预览检测框 | LabelMe JSON、YOLO TXT、标签备份 |
| 模型训练 | 选择数据集和权重，设置轮数、批量、尺寸和设备，查看日志与指标，停止任务 | best.pt、last.pt、results.csv、训练曲线 |
| 普通推理 | 选择 PT 或静态 ONNX 模型，对图片、目录或视频进行检测 | 检测结果图、框坐标、置信度、耗时和结果记录 |
| INT8 量化 | 选择模型与校准数据，启动导出和量化，查看体积与耗时对比、推理预览 | FP32 ONNX、INT8 ONNX、量化报告 |
| INT8 推理 | 加载量化模型，检查量化结构并运行独立推理 | INT8 检测图与结果记录 |

摄像头可以作为推理来源输入，但本次整理没有进行实机摄像头验收。

## 技术方案

### C++ 与 Python 通信

主界面通过 QProcess 的参数列表启动 Python，避免依赖拼接的 shell 命令。Python 输出带 `@@BOTTLE_EVENT@@` 前缀的单行 JSON，C++ 进行 UTF-8 增量解码和按行解析。

训练任务发送批次损失、轮次指标与完成事件；推理任务发送每帧的图片路径、检测框和耗时。图片和模型保存在文件中，事件仅传递路径及结构化信息，界面据此加载结果。

用户点击停止后，C++ 通过标准输入发送 stop 命令，Python 在安全检查点退出。超时仍未退出时，Windows 端结束进程树。任务只有在正常退出并收到完成事件后才显示成功。

### 标注与标签转换

项目启动独立的官方 LabelMe 窗口进行实际编辑。Qt 标注页面提供目录管理和只读预览，不直接代替 LabelMe 编辑器。

LabelMe 使用 JSON 保存标注；桥接程序将 bottle 矩形或多边形转换成 YOLO 检测框，多边形取外接矩形。YOLO 每行格式为：

```text
0 center_x center_y width height
```

坐标按图片宽高归一化，类别固定为 0。同步前检查 JSON，并在替换已有 YOLO 标签前备份。训练前检查 JSON 与 YOLO 标签是否一致，避免使用过期标注。

### YOLO11n 训练与推理

项目基于 Ultralytics YOLO11n。默认训练包含 bottle-transfer 权重迁移方案，从原始 COCO 模型中保留 bottle 对应的分类参数，将输出转成单类模型，再进行微调。普通训练方案也可通过命令行选择。

训练在后台运行，界面显示 loss、Precision、Recall、mAP50 等指标。推理支持 PT 模型和静态 batch=1 ONNX 模型，展示目标框、置信度与耗时。未检测到目标时仍显示当前图片，空检测结果不等于程序失败。

### INT8 量化

先将 PT 模型导出为固定输入尺寸的 FP32 ONNX，再使用 ONNX Runtime 进行静态 QDQ INT8 量化，主要量化 Conv/MatMul。校准图片来自数据集的 train 分区，预处理与推理保持一致。

量化程序检查 ONNX 结构、INT8 权重及量化节点，并实际加载运行。报告记录模型体积和同条件下的模型执行耗时。该方案包含保留浮点的运算，不能理解为所有运算都使用 INT8。

INT8 通常有利于减小体积，但不保证在当前 CPU 上更快；量化后仍需另外评估检测精度。

## 典型使用流程

1. 根据 README 安装 Python 环境、LabelMe 和 Qt 编译工具链，构建并启动程序。
2. 使用 `prepare_dataset.py` 准备演示数据，或准备自己的 bottle 单类数据集。
3. 在标注页打开图片目录，启动 LabelMe 编辑并保存 JSON，回 Qt 同步 YOLO 标签。
4. 在训练页选择 data.yaml 和初始权重，配置参数并开始训练，查看进度和输出目录。
5. 在普通推理页选择训练得到的 best.pt 和待检测图片，检查检测结果。
6. 在量化页选择模型和校准数据，执行量化并查看预览与报告。
7. 在 INT8 推理页选择 model.int8.onnx，独立运行并与普通模型比较。

## 源码结构

| 文件或目录 | 作用 |
|---|---|
| `cpp/` | Qt 主界面、标签预览、任务面板、进程通信和原生测试 |
| `train_worker.py`、`bottle_transfer.py`、`training.py` | 训练入口、单类迁移与数据/参数校验 |
| `infer_worker.py`、`vision_runtime.py` | 推理入口、图像处理、模型运行和后处理 |
| `quantize_worker.py` | ONNX 导出、INT8 校准量化与报告生成 |
| `events.py` | JSONL 事件、停止指令和工作进程生命周期 |
| `labelme_bridge.py`、`labels.py`、`labelme_config.yaml` | LabelMe 启动配置、格式转换和 YOLO 标签读写 |
| `prepare_dataset.py` | 下载 COCO128 并筛选 bottle 示例 |
| `tests/` | Python 回归测试和可选 LabelMe 窗口测试 |
| `scripts/privacy_check.py`、`.githooks/` | 上传与提交前隐私检查 |
| `build_cpp.ps1`、`run.bat` | Windows 编译部署与启动 |
| `requirements.txt`、`requirements-labelme.txt` | 训练/推理环境和独立标注环境依赖 |

详细课堂需求保留在各 `*_requirements.md` 文件中。环境安装与构建命令见 [README](README.md)，上传方法见 [GITHUB_UPLOAD](GITHUB_UPLOAD.md)。

## 数据、隐私与验证边界

源码仓库不包含数据集、个人图片、标注、模型权重、运行日志、截图或虚拟环境。运行过程中生成的文件保存在本地，并由忽略规则排除。项目训练、推理和量化本身不需要 AI API Key。

默认 COCO128 筛选得到的瓶子图片仅有 6 张，只适合检查流程。实际应用需要扩大数据规模，独立划分验证与测试数据，并评估不同光照、遮挡和背景下的效果。

本次清理检查文档引用、Python 语法和隐私规则，不重新声明训练、量化、Qt 窗口或摄像头已在当前源码副本中完成运行验收。保留的自动化测试可按 README 在准备好环境后执行。
