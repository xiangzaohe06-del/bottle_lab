# Bottle Lab：Qt C++、Python通信、INT8量化与推理

**训练效果改进（2026-10-30）**：已完成保留瓶子分类权重的640微调及公平评估，使用说明与限制见 [TRAINING_IMPROVEMENT.md](TRAINING_IMPROVEMENT.md)。以后Qt训练默认使用该迁移方案，复现本次10轮训练可运行 `train_improved.bat`。

**2026-10-30课堂版已完成**：默认run.bat启动bin/BottleLabClassroom.exe，提供LabelMe标注、训练实时指标、普通模型推理、INT8量化及INT8模型推理五页。今日演示步骤、方案和实测边界见[CLASSROOM_2026-10-30.md](CLASSROOM_2026-10-30.md)。通信、量化、推理需求分别见communication_requirements.md、quantization_requirements.md、inference_requirements.md。

适用日期：2026-10-16。最小链路：小型真实数据集 → 检查/修改矩形标注 → YOLO11n 训练 → 保存权重 → 图片推理。

**教师的 `26-27_工程案例.xls` 未提供，尚未填写，也无法核验全班场景是否重复。**
可向表格填写的候选描述：`桌面及回收场景瓶子单类目标检测与标注训练系统（bottle）`。
提交前仍需由你打开老师原表确认未重复，并填写姓名、学号等实际字段。

## 1. 启动 C++ 界面
**主界面使用 C++17 + Qt6 Widgets，实际标注由官方 LabelMe 7.8.1 独立窗口完成。** C++负责目录管理、启动LabelMe、JSON同步、只读预览及训练控制；Python负责JSON转换和YOLO训练/推理。
双击 `run.bat` 或 `bin/BottleLabClassroom.exe` 打开新版。交付的bin包含C++主界面的Qt运行库；LabelMe另需Python环境及其PySide6依赖。
训练页会自动寻找本项目 `.venv` 或本机本次课堂测试环境，也可手工修改“Python训练环境”。换电脑训练时，按下面命令安装Python依赖。

在本文件所在目录打开终端，建议 Python 3.12/3.13；本机实测3.13.9。

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
```

若官方PyPI下载较慢，可在安装命令后添加 `--index-url https://pypi.tuna.tsinghua.edu.cn/simple`。

如果 ensurepip 失败，使用已有 Python 的 pip 引导：
```powershell
python -m pip --python .venv\Scripts\python.exe install pip
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
```
requirements.txt安装训练、推理、ONNX导出及INT8量化的Python依赖；requirements-tested.txt记录实际测试版本。LabelMe另用requirements-labelme.txt。旧Python主界面已清理，当前主界面源代码集中在cpp/。
LabelMe的独立安装方法见第4节。本机环境随项目搬迁，标注环境在项目.labelme，训练环境在项目.venv；界面会自动寻找这两个目录。
本机两个环境仍共享基础Python D:\python中的部分依赖，因此整个目录不能直接当成跨电脑免安装包；换电脑请按依赖清单重新建环境。
PyTorch 默认安装是否包含 CUDA 由平台决定；课堂先用 cpu。

### 从C++源代码编译
安装与Qt套件兼容的C++编译器、CMake及Ninja，将Qt/编译器加入PATH，或在Qt Creator中打开 `cpp/CMakeLists.txt`。
```powershell
cmake -S cpp -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="D:/QT/6.12.0/mingw_64"
cmake --build build --parallel 4
```
也可使用 `build_cpp.ps1` 指定Qt与编译器路径构建、部署到bin；Qt动态库和编译器运行库随可执行程序分发。

## 2. 数据集方案与下载
来源为官方 COCO128 示例集（约 7 MB 压缩包），筛选 COCO 的 bottle 类（原编号39），删除所有其他类标签，将 bottle 改为0。
默认最多24张，但上游 COCO128 实际只有 **6张含瓶子的图片、18个瓶子框**；本次固定 seed=42 划分为训练5张、验证1张，二者不重叠。未引入合成图冒充真实数据。
已交付的 datasets/bottle 可直接使用，无需重复下载。

```powershell
# 已有数据集不会覆盖；重新生成请换输出目录
python prepare_dataset.py --output datasets/bottle_new --cache cache --limit 24
# 离线已有ZIP时：
python prepare_dataset.py --archive cache/coco128.zip --output datasets/bottle_offline
```

目录：
```text
datasets/bottle/
  data.yaml              # names: {0: bottle}
  classes.txt
  manifest.json          # 来源、ZIP校验值、seed、逐图分区及框数
  images/train/          # 5张
  images/val/            # 1张
  labels/train/          # 类别0的YOLO txt
  labels/val/
```

本例仅有正样本，用于验证流程；不是完整训练数据方案。COCO 图像来自不同来源，使用前需遵守原图许可；COCO 标注许可见官方条款。Ultralytics 包许可见其仓库（AGPL-3.0/企业许可）。

## 3. 使用 LabelMe 完成标注
1. 启动run.bat，进入“LabelMe标注”，导入 `datasets/bottle/images/train`，确认顶部LabelMe的Python环境。
2. 点击“用LabelMe标注”。程序先将已有YOLO框迁移成同名LabelMe JSON（已有JSON绝不覆盖），然后打开真正的LabelMe窗口。
3. 在LabelMe菜单/右键菜单选择 **Create Rectangle**，点击两个对角位置画框，类别填 **bottle**。
4. 在LabelMe中编辑、移动、删除框；按 **Ctrl+S** 保存JSON。首次保存时选图片所在目录、同名JSON。
5. 保存后关闭LabelMe。C++程序自动将该目录的JSON转换为YOLO标签并刷新预览；也可在LabelMe关闭后点击“同步JSON→YOLO”。
6. 对val目录重复以上操作，然后到训练页开始训练。C++预览区仅支持滚轮缩放、中键平移、适应窗口，不能修改标注。

JSON是LabelMe的可编辑标注源，位于图片旁边；YOLO txt是训练用导出文件。已有数据集JSON来自原YOLO标注的格式迁移，不代表新的人工作业。
矩形直接转换；多边形转换为轴对齐外接矩形，不会训练分割网络。其他类别、线、点、圆等不支持的形状会拒绝导出。
同步前先校验该目录所有JSON；缺失JSON的图片会跳过，绝不默认为负样本。明确保存shapes为空列表的JSON才会导出空txt。
被替换的YOLO标签会备份到标签目录下的 `.labelme_backups/时间戳/`；重复同步未变化标签不会重复备份。
训练前会检查已有JSON与YOLO标签是否一致，修改JSON后未同步将阻止训练。标注/同步期间不能启动训练，训练期间也不能从主界面启动标注或同步。

## 4. LabelImg / LabelMe 学习与安装说明
LabelMe是当前标注工具，已实际安装并进行自动窗口组件测试；具体范围见TEST_REPORT.md。LabelImg仅保留为可选学习工具。
LabelMe使用独立环境，避免影响训练依赖。

**LabelImg**：官方仓库已经归档，不再活跃维护。可用单独的 Python 3.10 环境尝试：
```powershell
py -3.10 -m venv .labelimg
.\.labelimg\Scripts\python.exe -m pip install labelImg==1.8.6
.\.labelimg\Scripts\labelImg.exe
```
若本机没有3.10，先安装该版本或直接采用本项目 GUI / LabelMe。
操作：Open Dir → Change Save Dir → 将输出格式切换为 YOLO → 类别仅设置 bottle → W创建框 → Ctrl+S保存 → D/A切换图片。
固定 classes.txt 只有 bottle，避免 bottle 变成其他编号；确认生成txt而非VOC XML。
老版 Qt 在新 Python 上可能有兼容问题，安装成功不等于标注操作通过测试。

**LabelMe**：
```powershell
python -m venv .labelme
.\.labelme\Scripts\python.exe -m pip install -r requirements-labelme.txt
.\.labelme\Scripts\labelme.exe
```
当前LabelMe版本要求Python 3.12及以上，建议使用本项目实测的Python 3.13。若venv的ensurepip失败，可按第1节的pip引导方法为.labelme安装pip。
回到C++标注页，将“LabelMe的Python环境”设为 `.labelme/Scripts/python.exe` 的完整路径。实际项目通过公开命令行 `python -m labelme` 启动，不依赖LabelMe的内部Python接口。
也可以独立转换：
```powershell
python labelme_bridge.py seed --images datasets/bottle/images/train
python labelme_bridge.py sync --images datasets/bottle/images/train
```
seed只补充缺失的JSON，sync以已保存JSON为准导出YOLO；对val目录同理。直接运行LabelMe时也应将JSON保存到对应图片旁边。

## 5. 训练与推理
进入“2 训练与实时指标”，确认Python训练环境，选data.yaml，模型yolo11n.pt；首次建议1轮、batch=2、imgsz=160、cpu。批次loss会实时更新表格，每轮验证指标及完成曲线同时显示。
点击开始，查看实时日志。运行中可切到标注页，但不要编辑正在训练的数据。
点击停止后等状态变成“已停止”，再关闭窗口。输出名称必须唯一。

也可以独立运行：
```powershell
python train_worker.py --data datasets/bottle/data.yaml --epochs 1 --batch 2 --imgsz 320 --device cpu --project runs --name classroom_1
python predict.py --weights runs/classroom_1/weights/best.pt --source datasets/bottle/images/val --device cpu
```
结果目录有 weights/best.pt、weights/last.pt、results.csv 等；GUI日志在 `runs/本次名称.console.log`。
10月30日完整实测记录由evidence/classroom_latest.txt指向，含训练、普通推理、量化、INT8推理的结果与截图。早期实验和用户训练结果仍保留。当前1轮小样本微调模型在默认阈值下未检出目标，流程成功不代表模型精度达标。
普通推理可选PT或ONNX；仅INT8页会验证真实INT8权重和QDQ结构。量化使用train图片校准，完成后本页预览推理并自动把模型路径传到INT8页。图片、图片目录、视频或摄像头0都可作为推理来源；摄像头/GPU需自行现场验收。
若先演示预训练模型检测，可在“3 模型推理”选择项目yolo11n.pt、尺寸640、来源val目录。它使用原COCO模型的bottle类，不能当成你自己单类微调的成绩。
失败请先看日志：网络/权重下载、缺依赖、无效YAML、显存不足均可能阻止训练。CPU可将尺寸降至160、batch降至1。
训练和推理调用的是已安装的官方包源代码，安装后可用 `python -m pip show ultralytics` 查找安装位置。

## 6. 测试与提交
```powershell
python -m unittest discover -s tests -v
# 原生C++ GUI测试（先编译；设置本机Python与Qt路径）：
$env:BOTTLE_TEST_PYTHON = (Resolve-Path .venv/Scripts/python.exe).Path
$env:QT_QPA_PLATFORM = "offscreen"
ctest --test-dir build --output-on-failure
```
原生QtTest使用 Qt offscreen，可在无桌面的环境执行；与人工逐项验收有区别。
可选真实训练测试：`bin/BottleLabClassroom.exe --smoke` 跑1轮CPU训练；`bin/BottleLabClassroom.exe --stop-smoke` 在真实训练开始后停止。完整四步验证：`bin/BottleLabClassroom.exe --classroom-smoke`。
LabelMe实际窗口组件测试：使用LabelMe环境运行 `python tests/labelme_real_smoke.py`，自动执行鼠标画矩形、保存JSON、重开回显及导出；它不属于默认快速测试。
测试由cpp/tests.cpp的集成测试、test_core.py后端测试和test_labelme_bridge.py转换测试组成。实际结果见evidence/labelme_*.json与测试日志。
结果及限制见 TEST_REPORT.md；需求文件 annotation_requirements.md、training_requirements.md 可直接给AI助手继续开发。
建议提交整个项目ZIP、需求文件、测试报告、训练结果；老师Excel需另外补充。

## 官方参考
- [COCO128及下载地址](https://docs.ultralytics.com/datasets/detect/coco128/)
- [YOLO11训练与推理接口](https://docs.ultralytics.com/models/yolo11/)
- [LabelImg安装与快捷键](https://github.com/HumanSignal/labelImg)
- [LabelMe安装及使用](https://github.com/wkentaro/labelme)
- [COCO使用条款](https://cocodataset.org/#termsofuse)
- [Ultralytics源代码及许可](https://github.com/ultralytics/ultralytics)
