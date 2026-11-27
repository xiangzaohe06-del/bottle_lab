# C++ / Python通信方案与验收（2026-10-30）

采用Qt QProcess启动独立Python工作进程。使用参数列表传入请求，用UTF-8标准输出中的JSON行返回事件；标准错误合并进日志。图片、权重、CSV等大文件写磁盘，通过事件传绝对路径，C++读取并显示。

## 协议
每条事件以 `@@BOTTLE_EVENT@@` 开头，随后是单行JSON，字段包含 `protocol: 1`、`event`、UTC时间和事件内容。普通库日志允许混入输出流。C++使用QStringDecoder增量解码，再按换行组帧；支持跨读取块、中文字符分片，拒绝无效版本和超长未完成行。

事件：started、train_epoch_start、train_batch、train_epoch、model_loaded、progress、frame、artifact、quantization_report、warning、error、stopped、done。

```json
{"protocol":1,"event":"frame","index":1,"total":5,"image":"C:/.../frames/000001.jpg","detections":[{"label":"bottle","confidence":0.83,"xyxy":[10,20,80,120]}],"inference_ms":8.2}
```
上述数字仅为协议示例，不是实测检测结果。

## 实现位置
- events.py：Python发消息、保存events.jsonl、接收stdin停止命令。
- cpp/ipc.cpp：消息分帧与校验、停止命令、超时结束进程树。
- train_worker.py / infer_worker.py / quantize_worker.py：三个真实工作进程。
- cpp/window.cpp：训练批次损失、每轮验证指标表、进度条和训练结果曲线。
- cpp/jobs.cpp：推理画面、检测框坐标与置信度表、量化报告和进度。

## 验收
1. Qt启动Python训练，每个批次更新loss，每轮更新P/R/mAP50，结束显示曲线和权重。
2. Qt启动Python推理，图片目录逐张、视频逐帧更新画面和检测表；零检测也显示当前帧。
3. 任务启动后仍可查看其他页面；为避免资源和数据竞争，同一时刻只运行一个训练/推理/量化任务。
4. stdin发送 `{"command":"stop"}`，工作进程在安全点停止；3秒未响应则结束进程树。停止和失败不得标记成功。
5. 正式训练/推理/量化必须同时满足正常退出、退出码0、收到done事件；推理结果图片也必须能读。
6. 日志和events.jsonl保留作课堂验收依据。实际执行结果以今日任务说明和evidence日志为准。
