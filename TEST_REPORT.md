# 实测记录（2026-10-16）

本文件区分已执行的验证与待人工验收的操作，需求文件不代表已验证。

## 2026-10-30：通信、模型量化和推理
- 当前入口run.bat → bin/BottleLabClassroom.exe，五页界面；具体步骤见CLASSROOM_2026-10-30.md。
- Python自动测试24项通过，原生QtTest15条PASS（含初始化/清理），0失败。记录为evidence/classroom_python_tests_20261030.txt、classroom_cpp_tests_20261030.txt。
- 编译后的实际Qt程序四步验证通过，evidence/classroom_20261030_102242_618/gui_pipeline.json status=passed：训练3批事件、2条epoch回调（同一轮及最终验证，不是2轮）、普通推理5帧、量化预览1帧、INT8独立推理5帧；表格、曲线和图片均实际加载。
- 对应四步输出为runs/gui_train_20261030_102242_618、runs/inference/gui_pt_20261030_102242_618、runs/quantization/gui_int8_20261030_102242_618、runs/inference/gui_int8_predict_20261030_102242_618。
- 真正INT8静态QDQ量化：350个INT8初始化张量、174个QuantizeLinear节点，ORT实际加载前向；FP32 ONNX 10,407,312字节，INT8 2,993,640字节，体积约28.8%，减少约71.2%。
- 同一CPU线程配置、同一探针图，3次预热及10次模型前向均值：FP32约3.27ms，INT8约7.00ms，INT8本次更慢。不把不同后端PT/ONNX的耗时当作量化加速证据。
- 普通和INT8独立推理均实际处理5张图；默认置信度0.25下检测数均为0。校准仅5张图，未评价独立精度，不能声明精度达标或无损。
- 首次完整测试发现Windows阻塞stdin读取影响库导入，已改为PeekNamedPipe轮询；新增保留开放stdin导入YOLO并停止的回归测试通过。首次失败/超时记录保留，最终成功记录以classroom_latest.txt为准。
- 视频解码/限帧已用生成短视频进行单元验证；硬件摄像头、GPU和现场人工完整操作未验证。
- 附加预训练演示：原yolo11n.pt、imgsz640、conf0.25在val图检出1个bottle（置信度约0.727）。仅用于演示推理画框，与单类微调和INT8结果分开。见runs/inference/pretrained_demo_20261030及evidence/pretrained_inference_demo_20261030.log。
- 后续历史章节记载的是10月16日功能，当前通信/量化/推理以上述结果为准。

## 当前 LabelMe 接入实测
- 当前入口：run.bat → bin/BottleLabLabelMe.exe。主界面为Qt C++，实际编辑在官方LabelMe 7.8.1独立窗口进行，通过公开CLI启动。
- 已在独立work/labelme-venv安装LabelMe 7.8.1，并确认从C++主界面启动的真实Labelme窗口已打开图片且正常响应。
- 实际LabelMe窗口组件自动测试通过：真实鼠标事件创建矩形、输入bottle、保存JSON、重开回显、移动框、删除框、保存空JSON并导出空YOLO。仅使用临时图片副本，复现原COCO框，不是新人工标注或检测精度评估。
- 上述可复核记录：evidence/labelme_actual.json、labelme_actual_saved.json、labelme_actual_yolo.txt、labelme_actual.log、labelme_actual.png。测试脚本固定7.8.1并使用其内部UI类；生产接入只使用公开CLI与JSON格式。
- Python测试15项通过：原有6项，加9项LabelMe转换/备份/缺失JSON保护/无效输入/重复文件名/未同步JSON阻止训练。见evidence/labelme_python_tests.txt。
- 打包后原生QtTest共11条PASS（9项功能及初始化/清理），0失败。覆盖只读预览、真实桥接脚本同步、非法JSON不覆盖标签、环境缺失、外部标注进程正常退出后自动同步、训练日志/失败/停止等。自动退出同步测试模拟外部进程退出，未对用户的LabelMe窗口强制关窗。见evidence/labelme_cpp_tests.txt。
- 现有6张图片的YOLO框已迁移成6个LabelMe JSON；原txt替换前保留.labelme_backups。迁移来源仍是原COCO标签，不声称已由人工重新标注。
- 真实新版C++训练已通过：runs/cpp_smoke_20261016_115826，1轮、CPU、batch=2、imgsz=160，退出码0、生成best.pt/last.pt/results.csv。JSON与YOLO一致性检查已实际参与此轮训练。状态见evidence/cpp_training.json。
- 原生预览与训练截图已检查：evidence/cpp_annotation.png、cpp_training.png。
- 旧C++窗口可能仍在运行，因此新版使用独立exe名称；旧bin/BottleLab.exe仅在本机保留以免影响未保存操作，不进入新版交付ZIP。

## 历史 C++ 界面迁移验证（自绘标注已被LabelMe替代）
- 历史入口：bin/BottleLab.exe；现已切换为上面的LabelMe入口。
- 本机编译：Qt 6.12.0、MinGW GCC 15.2.0、CMake + Ninja，Release构建完成。源代码及CMake工程在cpp/，Qt Creator可直接打开。
- 原生QtTest：7项功能测试全部通过，加初始化/清理共9项PASS，0失败。覆盖标签往返、空标签、非法标签、路径映射/裁剪、鼠标画框/移动/边界/删除/缩放/平移、保存回显、未保存取消/损坏标签保护、QProcess日志/正常/失败/停止、无法启动恢复。记录见evidence/cpp_tests.txt。
- 历史C++ GUI训练：`runs/cpp_smoke_20261016_113759`，CPU、1轮、batch=2、imgsz=160，退出码0；相关结果目录保留。
- 真实C++ GUI停止：`runs/cpp_stop_20261016_113829`，监测到训练启动后执行停止；退出码62097、stopped=true、success=false，符合主动终止预期。见evidence/cpp_stop.json。
- 交付bin目录附带Qt运行库、平台插件、MinGW运行库；停止实验在PATH只保留Windows系统目录的环境中运行成功。
- 打包后的原生测试在同样无系统Qt路径的环境中再次9项PASS；Python后端6项测试也通过。记录分别为evidence/cpp_tests_deployed.txt、cpp_backend_tests.txt。
- 历史测试有离屏字体目录/布局插件警告，但相应功能测试通过；当前LabelMe界面验证以本文件首节为准。
- 迁移时修复了Windows根目录路径遍历边界，测试的取消操作改为点击真实Cancel按钮。

## 已执行
- 下载官方 coco128.zip：6,983,030字节；SHA256 `61e5e3028863d8ffc3b81d6a514603954889f0edd5e4b44c4ce60b2da99aeb8e`。
- 筛选 bottle：6张图片、18框；训练5张/验证1张，seed=42。manifest.json记录全部图像与分区。
- 真实数据集校验通过：图片可读、标签类别和归一化坐标合法、无图像内容重复。
- 核心6项 unittest 测试通过：标签往返与空文件、裁剪和非法输入、路径映射、筛选/划分/重复检测/防覆盖、ZIP路径安全、训练参数。

## 模型结果与运行环境
- Windows，Python 3.13.9，Ultralytics 8.3.221，PyTorch 2.14.0+cpu；其余关键版本见 requirements-tested.txt。
- 历史真实推理：用早期一轮训练生成的best.pt对1张验证图推理，成功输出图像到runs/predict/bottle；**默认阈值下没有检测结果，未生成目标标签**。图像和evidence/inference.log仍保留；旧版重复演示训练目录已清理。
- C++界面完整运行验证集指标：P≈0.0204，R=1，mAP50≈0.0452，mAP50-95≈0.0317；验证集仅1张、1目标，不能外推。
- 本次清理保留C++源码、bin运行库、Python后端、数据集、预训练权重、当前原生验证记录、用户自行运行的训练结果和实际训练环境。

## 已遇到并处理的问题
- Windows沙箱阻止临时测试文件的读写和清理：改为获准在正常权限下测试。
- 初次创建venv时ensurepip失败：使用现有pip向venv安装依赖。
- 标签往返测试使用严格浮点相等产生误报：改为5位小数容差比较，保持实际坐标精度。
- 官方PyPI下载慢：改用清华PyPI镜像安装相同版本依赖。
- 显式加载Windows微软雅黑字体，状态路径自动换行，画布占用主要窗口空间；正常桌面显示仍需人工验收。

## 未完成/不作验证声明
- 教师原始26-27_工程案例.xls未提供，未填写；全班应用场景是否重复尚未确认。
- LabelImg未安装；LabelMe已安装并完成上述自动窗口组件测试，未作人工完整验收声明。
- 无人工完整桌面验收、无真实GPU测试、无跨操作系统验证。
- 无模型泛化能力或精度达标声明：样本太少、验证集只有1张，没有独立测试集。
- 标注编辑由LabelMe提供；JSON桥接只支持bottle矩形/多边形转检测框。无分割训练、断点续训或推理GUI。
