# Bottle Lab

基于 **Qt 6 / C++17 + Python** 的瓶子目标检测桌面应用，集成标注、训练、推理和 INT8 量化，适合课堂实验与学习。

## 主要功能

- **图片标注**：启动官方 LabelMe，保存 JSON 并同步为 YOLO 标签。
- **模型训练**：使用 YOLO11n，实时显示进度、日志、损失与验证指标。
- **目标检测**：支持 PT / ONNX 模型，显示检测图片、目标框与置信度。
- **INT8 量化**：导出并量化 ONNX 模型，查看体积、耗时及推理结果。

C++ 通过 QProcess 启动 Python，使用 JSONL 事件实时更新界面。

## 快速开始

1. 安装 Python、Qt 6 和匹配的编译工具链。
2. 安装依赖，准备数据集与初始权重。
3. 编译项目，运行 `run.bat`。

具体命令见 [安装与运行](GETTING_STARTED.md)。

## 更多说明

- [项目介绍与技术架构](PROJECT_OVERVIEW.md)
- [GitHub 上传与隐私保护](GITHUB_UPLOAD.md)
- [隐私审查范围](PRIVACY_REVIEW.md)
- [第三方组件与许可证](THIRD_PARTY_NOTICES.md)

源码不包含数据、模型、虚拟环境或运行记录。演示数据较小，不代表实际检测精度；INT8 是否加速需以本机测试为准。
