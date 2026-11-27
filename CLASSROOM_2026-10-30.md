# 2026-10-30课堂任务：通信、量化与INT8推理

项目位置：桌面bottle_lab。双击run.bat启动今日版bin/BottleLabClassroom.exe。原LabelMe标注和已有训练结果保留。

## 对应教师的三项任务
| 课堂任务 | 已实现的操作入口 | 核心代码 |
|---|---|---|
| C++启动Python训练和推理，实时显示结果 | 页2训练指标表/曲线，页3推理画面/检测表 | cpp/ipc.cpp、cpp/window.cpp、cpp/jobs.cpp、events.py、train_worker.py、infer_worker.py |
| 选择量化方案并在Qt启动，实时显示推理结果 | 页4：静态INT8 QDQ、进度、体积/耗时对比、INT8推理预览 | quantize_worker.py、vision_runtime.py |
| 使用量化模型推理并在Qt实时显示 | 页5：选择model.int8.onnx，启动后逐帧显示 | infer_worker.py --require-int8、cpp/jobs.cpp |

## 演示顺序
1. 页2：数据集保留默认，模型yolo11n.pt，CPU、1轮、batch=2、尺寸160，新名称后开始。观察批次loss、每轮P/R/mAP50、进度和结果曲线。训练结束后权重自动传给页3、页4。
2. 页3：选择图片目录或视频，点击开始推理。观察每一帧画面和检测表；默认置信度0.25。没有框也会显示当前图片。
3. 页4：选训练权重、data.yaml，尺寸160、校准上限5、推理来源选val。点击开始量化并预览INT8推理。观察导出、校准、量化、测试进度，以及体积与模型耗时对比。
4. 页5：自动接收新INT8模型路径。选择图片/视频来源后开始推理，确认实际使用ONNX Runtime CPU和INT8文件。
5. 每页可打开结果目录，检查权重、ONNX文件、JSON报告、结果图与事件日志。每次实验使用不同名称。

## 通信与量化要点
采用QProcess子进程+UTF-8 JSON行消息；普通库日志保留，结构化事件驱动表格、图片与进度条。图片等大文件通过本机路径传递。停止通过stdin命令，超时才结束进程树。

量化采用ONNX Runtime静态INT8 QDQ，对Conv/MatMul进行按通道权重量化，使用训练集真实图片校准。输入仍为float32，未支持算子保持浮点。基准与FP32 ONNX比较，量化不保证加速或精度不变。

## 实测记录入口
- 已编译的真实Qt程序四步通过：训练3批事件、2次同一轮的epoch回调（训练及最终验证），普通推理5帧、量化预览1帧、INT8独立推理5帧，训练表格/曲线及推理画面均实际显示。
- 实际FP32 ONNX 10.41MB → INT8 2.99MB，减少约71.2%。同一ORT CPU线程设置下，FP32约3.27ms、INT8约7.00ms；本次INT8没有加速。
- Python24项测试通过；原生QtTest15条PASS（含初始化/清理），0失败。完整界面测试属于真实模型流程，单元测试中的示例框仅验证通信/显示，不计作真实模型检测成绩。
- Python自动测试：evidence/classroom_python_tests_20261030.txt。
- C++原生测试：evidence/classroom_cpp_tests_20261030.txt。
- 完整GUI实测：evidence/classroom_latest.txt指向本次四步流水线的记录目录，包含gui_pipeline.json和四张真实界面截图。
- 独立量化验证：runs/quantization/backend_int8_20261030/quantization_report.json。
- 实测数值与最终验收状态以以上文件及随交付的测试摘要为准。

## 已知限制
只有6张图片（训练5/验证1），不是正式数据集。已有小模型训练轮数少，默认阈值下可能没有检测框。完成执行链路不等于检测精度达标。
校准只有5张图，未作独立量化精度评估。实测INT8可能比FP32慢，报告会保留真实数值。
自动化测试含生成的短视频，不等于摄像头和所有视频编码均已人工验收；GPU/摄像头未验证。

## 可看到检测框的预训练演示
在页3选择项目根目录yolo11n.pt，来源选择val目录，尺寸设640、置信度0.25，使用新任务名称。已实际验证该配置检出1个bottle，置信度约0.727；记录在runs/inference/pretrained_demo_20261030/results.json。
这使用原COCO预训练模型，和本项目1轮单类微调模型的0检测结果分开记录，不能作为单类训练效果提升的证据。

## 安装与复现
Python依赖：.venv/Scripts/python.exe -m pip install -r requirements.txt。LabelMe保持独立.labelme环境。
C++编译：build_cpp.ps1 -BuildDir ./build-classroom，或Qt Creator打开cpp/CMakeLists.txt。
完整GUI验证：bin/BottleLabClassroom.exe --classroom-smoke（会真实训练、量化并保存新实验，需等待结束）。

官方参考：[ONNX Runtime量化](https://onnxruntime.ai/docs/performance/model-optimizations/quantization.html)、[Ultralytics ONNX导出](https://docs.ultralytics.com/modes/export/)。本项目固定Ultralytics 8.3.221，具体导出参数按已安装版本实现。
