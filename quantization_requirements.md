# 模型量化方案与验收（2026-10-30）

方案：YOLO11检测模型 → 静态batch=1 FP32 ONNX（opset17、无内置NMS）→ ONNX Runtime静态INT8 QDQ。

## 量化设置
- 从指定data.yaml的train目录读取真实图片做MinMax校准，不用val作为校准集。
- Conv、MatMul权重按通道量化为QInt8，激活使用QInt8，QDQ表示，S8S8。
- 未支持的算子保持浮点，因此是混合精度图；模型输入仍是float32归一化图像。
- 校准和推理共用同一letterbox、BGR→RGB、NCHW、除255预处理。
- 原PT权重不修改；在独立临时目录导出后保存model.fp32.onnx和model.int8.onnx。

## Qt界面
“4 INT8量化”页指定Python、模型、校准YAML、校准张数上限、尺寸、量化后推理来源、输出目录和名称。实时显示导出/校准/量化/测试进度，完成后自动在本页显示INT8推理画面。INT8模型路径自动传给“5 INT8模型推理”页。

## 输出及验收
- model.fp32.onnx、model.int8.onnx、quantization_report.json、events.jsonl。
- 报告含FP32/INT8字节数、体积比、CPU耗时、INT8权重和QDQ节点计数、校准图片路径与SHA256。
- 使用ONNX checker和ONNX Runtime实际加载，确认存在INT8权重及QuantizeLinear节点，执行实际前向推理并检查有限输出。
- 两种模型使用相同CPU线程数、同一张探针图；3次预热、10次模型前向计时，不含预处理、NMS及文件I/O。该耗时不能等同于整个应用的FPS。
- 不承诺提速；必须如实展示变慢的测量。模型体积与FP32 ONNX相比，不将PT文件大小作为相同存储精度的对比。
- 当前只有5张校准图，适合课堂流程验证。未完成独立精度评估，不能宣称INT8精度无损或可部署。
