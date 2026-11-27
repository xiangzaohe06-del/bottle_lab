# 普通 / INT8模型推理需求（2026-10-30）

“3 模型推理”：支持PT及静态ONNX检测模型。“5 INT8模型推理”：只接受真正含INT8权重与QDQ节点的ONNX，拒绝把FP32 ONNX改名冒充INT8。

## 功能
- 来源：单张图片、图片目录、视频文件；摄像头填写0（硬件可用性需人工检查）。默认最多处理300帧，可设置上限。
- Qt通过QProcess启动infer_worker.py；逐图/逐帧发送frame事件，主界面显示画面、bottle框、类别、置信度、坐标、模型耗时和本帧总耗时。
- 置信度、IoU可调；PT设备可填cpu或GPU编号；ONNX使用CPU和模型自身固定输入尺寸。
- PT使用Ultralytics推理；ONNX使用ONNX Runtime，解码YOLO11原始xywh及类别分数，再执行NMS和坐标映射。
- 仅输出bottle。支持单类bottle模型及包含bottle的COCO模型，导出标签统一映射到0。
- 无检测时显示当前图像及“No bottle above threshold”，检测表为空，不把空结果当成程序失败。
- 新任务清除上一任务的旧画面，避免误看旧结果；名称不得与已有输出目录重复。
- 可停止，失败显示原因并保留日志；运行中关闭主窗口会要求先停止。

## 输出
每个任务有events.jsonl、results.json、frames/绘制结果图、labels/YOLO文本（无目标为空文件）；控制台日志位于任务目录旁的名称.console.log。

## 验证范围
普通与INT8模型必须分别实际运行并产生界面画面；多帧事件必须实际流入Qt。图片/视频测试、摄像头人工验收和模型精度评估应分开记录。本文件定义验收要求；源码副本的检查范围见 README.md，历史结果和 evidence 不随源码分发。
