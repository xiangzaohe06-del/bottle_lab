# 瓶子单类标注功能需求（2026-10-16）

## 场景与范围
桌面软件用于整理“桌面/回收场景中的瓶子目标检测”训练数据。仅标注 bottle，类别编号固定为 0。
当前版本：C++17 + Qt6 Widgets主界面，通过公开命令行启动官方LabelMe 7.8.1完成实际标注。
默认运行bin/BottleLabClassroom.exe。标注页由C++提供目录管理、LabelMe启动、同步和只读YOLO预览；实际编辑、未保存提示与JSON保存由LabelMe负责。

## 功能与验收
| 编号 | 功能 | 可复现的验收操作 |
|---|---|---|
| A01 | 导入图片目录、图片列表和切换 | 选择 datasets/bottle/images/train，逐张切换 |
| A02 | 滚轮缩放、中键拖动平移、适应窗口 | 放大后中键拖动，再点击适应窗口 |
| A03 | 创建矩形框 | 点击用LabelMe标注，在真实LabelMe中Create Rectangle，类别bottle |
| A04 | 选择和移动框 | 在LabelMe编辑模式中进行，C++预览不得改变框 |
| A05 | 删除框 | 在LabelMe选择并删除；明确保存空shapes才导出空标签 |
| A06 | JSON与YOLO导出 | LabelMe Ctrl+S保存JSON；关闭后自动转换为 `0 cx cy w h` |
| A07 | 标签回显 | LabelMe重开读取JSON；C++同步后按原图坐标预览YOLO框 |
| A08 | 防止误丢标注 | 不覆盖已有JSON；替换YOLO前备份；转换前校验全部JSON；LabelMe运行期间阻止退出主程序 |
| A09 | 错误可见 | 无法解码、非法类别/数值、损坏标签、保存失败均提示；不把损坏标签当空标注覆盖 |

## 文件规则
标准数据集：`images/train/a.jpg` 对应 `labels/train/a.txt`；val 同理。
普通图片目录：`照片/a.jpg` 对应 `照片/labels/a.txt`。
LabelMe源文件与图片并排，例如images/train/a.json；seed从已有YOLO框迁移JSON，只补缺失文件。
sync只处理有JSON的图片；未保存JSON的图片保持已有YOLO不变，防止误当成负样本。
`classes.txt` 内容仅一行 bottle；训练配置 names 同样只有 bottle。
同一目录不同扩展名但同名图片共用标签文件，请先重命名避免冲突。

## 标注规范
框住瓶身与瓶盖的可见整体，尽量贴边；每个可见瓶子各一个框。
透明瓶、遮挡瓶按可见范围标注；无法分辨的极小目标本次不新增。
不要标注杯子、罐子或人；全部瓶子都应标注，否则训练时会被当成背景。
COCO 原始框保留原始规范；不要在同一次小实验中混用不同标注口径。

## 最小版本限制
实际编辑能力由LabelMe提供；当前桥接仅接受bottle的矩形和多边形，多边形导出为外接矩形。
不支持分割训练、其他类别或其他形状的导出；不支持VOC XML导入。训练/推理及主界面仍保留原功能。
源码副本的检查范围见 README.md；需求表不是已通过测试的声明。历史日志和验收报告不随 GitHub 源码分发。
