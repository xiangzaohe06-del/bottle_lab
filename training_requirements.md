# YOLO11n 训练功能需求（2026-10-16）

## 技术与输入
界面使用 C++17 + Qt6 Widgets；C++ QProcess 启动 Ultralytics Python 工作进程；训练/推理入口分别为 train_worker.py、infer_worker.py。默认训练使用 bottle-transfer 单类权重迁移方案，命令行可用 --preset standard 选择普通训练。
Python训练环境可在C++界面指定，自动优先查找项目.venv和本机已准备的课堂环境。
输入为单类 bottle 数据集 YAML；图像位于 images/train、images/val，标签位于 labels/train、labels/val。
相对 path 按 YAML 所在目录解析，工作进程生成绝对路径配置，避免 Ultralytics 全局数据目录影响。

## 功能与验收
| 编号 | 功能 | 预期行为 |
|---|---|---|
| T01 | YAML 选择及检查 | names 仅 bottle；train/val 均非空；图像可读、标签合法、每个分区存在目标 |
| T02 | 防止数据泄漏 | 对图像内容 SHA256 去重，拒绝 train/val 重复和分区内部重复 |
| T03 | 参数设置 | 模型、本地权重、epochs、batch、imgsz、device、输出目录、本次名称 |
| T04 | 参数校验 | epochs/batch >= 1，imgsz 为32倍数，device 为 cpu 或单个GPU编号，名称禁止路径字符 |
| T05 | C++ QProcess 后台训练 | 使用所选Python环境启动工作进程，参数列表传递；界面仍可响应；禁止重复开始和运行中改参数 |
| T06 | 日志 | 合并 stdout/stderr，增量 UTF-8 解码、滚动显示，并写 runs/名称.console.log |
| T07 | 停止 | stdin 发送 stop 命令，在安全检查点停止；3秒后未结束则结束进程树；明确标记已停止，不宣称成功；workers=0 避免数据加载子进程 |
| T08 | 结束与失败 | 根据退出码/退出状态显示结果；启动失败恢复按钮；运行期间关闭窗口要求先停止 |
| T09 | 结果文件 | request.json、dataset.resolved.yaml；正常训练后 Ultralytics 生成 results.csv、args.yaml、weights/best.pt、weights/last.pt 及曲线图片 |
| T10 | 保护已有实验 | 本次名称已存在即拒绝启动，要求使用新名称 |
| T11 | LabelMe一致性 | 有JSON时必须与YOLO框一致，否则提示先同步；LabelMe/同步期间阻止启动训练 |
| T12 | 实时结果 | JSON批次事件更新loss及进度，每轮更新P/R/mAP表格，完成显示results.png曲线；best.pt自动传给推理和量化页 |

## 推荐最小实验
首次：epochs=1，batch=2，imgsz=320，device=cpu。只有流程验证意义。
正式扩展：自己收集更多瓶子图片、加入负样本，重新划分独立验证/测试集，再增加轮数和图像尺寸。
本项目样本量极小、没有独立测试集，不承诺精度或部署能力。

## 结果解释与限制
首次使用会下载 yolo11n.pt；网络失败将在日志中报告，可先下载权重再填本地路径。
停止优先使用协议命令，超时后结束进程树；通常不会保存当前轮权重，保留的部分结果不能当成完整训练。
只支持单台机器、单GPU或CPU；没有断点续训或训练队列。2026-10-30新增普通/INT8推理GUI与静态INT8量化GUI，详见今日需求文件。
本文件定义需求，不代表本次已完成运行验收。源码副本的检查范围见 README.md；历史日志和验收报告不随 GitHub 源码分发。
