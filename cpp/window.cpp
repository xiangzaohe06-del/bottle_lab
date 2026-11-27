#include "window.h"
#include "labels.h"
#include <QtWidgets>
#include <QDesktopServices>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <stdexcept>

static QString errorMessage(const std::exception &e) { return QString::fromUtf8(e.what()); }
static QString findPython(const QString &root);
static QString findLabelmePython(const QString &root) {
    for (const auto &relative:{".labelme/Scripts/python.exe","../../work/labelme-venv/Scripts/python.exe",".labelme/bin/python"}) {
        auto path=QDir::cleanPath(root+"/"+relative);
        if (QFileInfo::exists(path)) return path;
    }
    return findPython(root);
}
static QProcessEnvironment annotationEnvironment() {
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8","1"); env.insert("PYTHONUNBUFFERED","1");
    env.remove("QT_PLUGIN_PATH"); env.remove("QT_QPA_PLATFORM_PLUGIN_PATH");
    return env;
}

Annotation::Annotation(const QString &root, QWidget *parent) : QWidget(parent), root_(root) {
    auto *layout=new QVBoxLayout(this);
    auto *form=new QFormLayout;
    labelmePython=new QLineEdit(findLabelmePython(root));
    form->addRow("LabelMe 的 Python 环境",labelmePython); layout->addLayout(form);
    auto *bar=new QHBoxLayout;
    auto *import=new QPushButton("导入图片目录");
    auto *launch=new QPushButton("用 LabelMe 标注");
    auto *sync=new QPushButton("同步 JSON → YOLO");
    auto *fitButton=new QPushButton("适应窗口");
    auto *open=new QPushButton("打开图片 / JSON 目录");
    for (auto *button:{import,launch,sync,fitButton,open}) bar->addWidget(button);
    layout->addLayout(bar);
    auto *help=new QLabel("在独立 LabelMe 窗口创建矩形，类别填 bottle，Ctrl+S保存。关闭 LabelMe 后自动同步为 YOLO 标签。下方仅预览导出结果；滚轮缩放、中键平移。");
    help->setWordWrap(true); layout->addWidget(help);
    auto *split=new QSplitter;
    list=new QListWidget; list->setMaximumWidth(250);
    canvas=new Canvas;
    split->addWidget(list); split->addWidget(canvas); split->setStretchFactor(1,1);
    layout->addWidget(split,1);
    status_=new QLabel("请导入图片目录"); status_->setWordWrap(true); layout->addWidget(status_);
    log_=new QPlainTextEdit; log_->setReadOnly(true); log_->setMaximumHeight(110); log_->setMaximumBlockCount(1000); layout->addWidget(log_);
    controls_={labelmePython,import,launch,sync};
    connect(import,&QPushButton::clicked,this,[this] {
        auto folder=QFileDialog::getExistingDirectory(this,"选择图片目录",root_+"/datasets");
        if (!folder.isEmpty()) openFolder(folder);
    });
    connect(launch,&QPushButton::clicked,this,[this]{launchLabelme();});
    connect(sync,&QPushButton::clicked,this,[this]{syncLabels();});
    connect(fitButton,&QPushButton::clicked,canvas,&Canvas::fit);
    connect(open,&QPushButton::clicked,this,[this] {
        if (!folder_.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(folder_));
    });
    connect(list,&QListWidget::currentRowChanged,this,&Annotation::switchImage);
    bridge.setProcessChannelMode(QProcess::MergedChannels);
    labelme.setProcessChannelMode(QProcess::MergedChannels);
    connect(&bridge,&QProcess::readyReadStandardOutput,this,[this] {
        QString value=bridgeDecoder_(bridge.readAllStandardOutput()); bridgeOutput_+=value; appendLog(value);
    });
    connect(&bridge,&QProcess::finished,this,[this](int code,QProcess::ExitStatus result) {
        QString tail=bridgeDecoder_(bridge.readAllStandardOutput()); bridgeOutput_+=tail; appendLog(tail);
        busy(false);
        if (code!=0 || result!=QProcess::NormalExit) {
            status_->setText("同步 / 准备失败；原有标签保留。请查看下方日志修正后重试。"); emit exported(false); return;
        }
        if (action_=="seed") { startLabelme(); return; }
        switchImage(list->currentRow());
        auto resultJson=QJsonDocument::fromJson(bridgeOutput_.trimmed().toUtf8()).object();
        if (resultJson.value("converted").toInt()==0) {
            status_->setText("未找到已保存的LabelMe JSON；YOLO标签保持原样。请先在LabelMe中Ctrl+S保存。");
            emit exported(true); return;
        }
        status_->setText(QString("LabelMe → YOLO 同步完成：%1张JSON、%2个框，跳过%3张无JSON图片；已保留被替换标签的备份。")
            .arg(resultJson.value("converted").toInt()).arg(resultJson.value("boxes").toInt()).arg(resultJson.value("skipped").toInt()));
        emit exported(true);
    });
    connect(&bridge,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) { busy(false); status_->setText("无法启动标签转换，请检查Python路径。"); appendLog(bridge.errorString()); emit exported(false); }
    });
    connect(&labelme,&QProcess::readyReadStandardOutput,this,[this] { appendLog(labelmeDecoder_(labelme.readAllStandardOutput())); });
    connect(&labelme,&QProcess::started,this,[this]{emit labelmeStarted();});
    connect(&labelme,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) { busy(false); status_->setText("无法启动LabelMe，请检查Python路径和requirements-labelme.txt安装情况。"); appendLog(labelme.errorString()); }
    });
    connect(&labelme,&QProcess::finished,this,[this](int code,QProcess::ExitStatus result) {
        appendLog(labelmeDecoder_(labelme.readAllStandardOutput())); busy(false);
        if (code==0 && result==QProcess::NormalExit) syncLabels();
        else status_->setText("LabelMe异常退出，未自动覆盖YOLO标签；请查看日志。已保存的JSON可稍后手动同步。");
    });
}
void Annotation::appendLog(const QString &text) {
    QString display=text; display.remove(QRegularExpression("\x1b\\[[0-?]*[ -/]*[@-~]"));
    auto cursor=log_->textCursor(); cursor.movePosition(QTextCursor::End); cursor.insertText(display); log_->setTextCursor(cursor);
}
void Annotation::busy(bool value) { for (auto *w:controls_) w->setEnabled(!value); }
void Annotation::startBridge(const QString &action) {
    action_=action; bridgeOutput_.clear(); bridgeDecoder_=QStringDecoder(QStringDecoder::Utf8);
    busy(true); status_->setText(action=="seed"?"正在将已有YOLO框准备为LabelMe JSON…":"正在检查LabelMe JSON并同步…");
    bridge.setWorkingDirectory(root_); bridge.setProcessEnvironment(annotationEnvironment());
    bridge.start(labelmePython->text(),{"-u",root_+"/labelme_bridge.py",action,"--images",folder_});
}
bool Annotation::launchLabelme() {
    if (running()) return false;
    if (canAnnotate && !canAnnotate()) { status_->setText("请等待训练结束后再编辑标注。"); return false; }
    if (folder_.isEmpty()) { status_->setText("请先导入图片目录"); return false; }
    startBridge("seed"); return true;
}
bool Annotation::syncLabels() {
    if (running()) return false;
    if (canAnnotate && !canAnnotate()) { status_->setText("请等待训练结束后再同步标注。"); return false; }
    if (folder_.isEmpty()) { status_->setText("请先导入图片目录"); return false; }
    startBridge("sync"); return true;
}
void Annotation::startLabelme() {
    busy(true); labelmeDecoder_=QStringDecoder(QStringDecoder::Utf8);
    status_->setText("正在启动LabelMe：使用Create Rectangle画框、Ctrl+S保存，关闭LabelMe后自动同步。");
    labelme.setWorkingDirectory(root_); labelme.setProcessEnvironment(annotationEnvironment());
    labelme.start(labelmePython->text(),{"-u","-m","labelme",folder_,"--output",folder_,
        "--labels","bottle","--validate-label","exact","--config",root_+"/labelme_config.yaml"});
}
bool Annotation::openFolder(const QString &folder) {
    if (running()) { status_->setText("请先关闭LabelMe并等待同步完成，再切换目录。"); return false; }
    QDir dir(folder);
    if (!dir.exists()) { QMessageBox::warning(this,"无法导入","图片目录不存在"); return false; }
    QStringList paths;
    QSet<QString> stems;
    for (const auto &info:dir.entryInfoList(QDir::Files,QDir::Name)) {
        if (!QStringList{"jpg","jpeg","png","bmp"}.contains(info.suffix().toLower())) continue;
        if (stems.contains(info.completeBaseName().toLower())) {
            QMessageBox::warning(this,"同名图片","同名不同扩展名的图片会共用标签，请先重命名。"); return false;
        }
        stems.insert(info.completeBaseName().toLower()); paths.append(info.absoluteFilePath());
    }
    QSignalBlocker blocker(list);
    list->clear(); paths_=paths; folder_=dir.absolutePath(); current.clear(); canvas->load(QPixmap(),{});
    for (const auto &path:paths_) list->addItem(QFileInfo(path).fileName());
    blocker.unblock();
    if (paths_.isEmpty()) status_->setText("该目录没有支持的图片"); else list->setCurrentRow(0);
    return true;
}
void Annotation::switchImage(int row) {
    if (row<0 || row>=paths_.size()) return;
    int old=paths_.indexOf(current);
    auto restore=[this,old] { const QSignalBlocker b(list); list->setCurrentRow(old); };
    try {
        QPixmap pixmap(paths_[row]);
        if (pixmap.isNull()) throw std::runtime_error("Cannot decode image");
        auto boxes=readLabels(labelPath(paths_[row]),pixmap.size());
        canvas->load(pixmap,boxes);
        for (auto *item:canvas->scene()->items()) if (item->type()==BoxItem::Type) item->setFlags(QGraphicsItem::GraphicsItemFlags());
        current=paths_[row];
        status_->setText(QString("YOLO导出预览 | %1 | %2 框 | 请在LabelMe中编辑并保存JSON")
                        .arg(QFileInfo(current).fileName()).arg(boxes.size()));
    } catch (const std::exception &e) { QMessageBox::warning(this,"无法加载",errorMessage(e)); restore(); }
}

static QSpinBox *spin(int min,int max,int value,int step=1) {
    auto *w=new QSpinBox; w->setRange(min,max); w->setSingleStep(step); w->setValue(value); return w;
}
static QString findPython(const QString &root) {
    for (const auto &relative:{".venv/Scripts/python.exe","../../work/venv/Scripts/python.exe",".venv/bin/python"}) {
        auto path=QDir::cleanPath(root+"/"+relative);
        if (QFileInfo::exists(path)) return path;
    }
    return QStandardPaths::findExecutable("python");
}
Training::Training(const QString &root,QWidget *parent) : QWidget(parent),root_(root) {
    auto *layout=new QVBoxLayout(this);
    auto *form=new QFormLayout;
    python=new QLineEdit(findPython(root)); form->addRow("Python 训练环境",python);
    data=new QLineEdit(root+"/datasets/bottle/data.yaml");
    auto *row=new QHBoxLayout; row->addWidget(data);
    auto *browse=new QPushButton("选择 YAML"); row->addWidget(browse); form->addRow("数据集配置",row);
    connect(browse,&QPushButton::clicked,this,[this] {
        auto path=QFileDialog::getOpenFileName(this,"选择配置",root_,"YAML (*.yaml *.yml)");
        if (!path.isEmpty()) data->setText(path);
    });
    model=new QLineEdit("yolo11n.pt"); form->addRow("模型权重/本地.pt",model);
    epochs=spin(1,10000,1); batch=spin(1,128,2); imgsz=spin(32,2048,320,32);
    form->addRow("轮数",epochs); form->addRow("批大小",batch); form->addRow("图像尺寸（32倍数）",imgsz);
    device=new QLineEdit("cpu"); project=new QLineEdit(root+"/runs");
    name=new QLineEdit("cpp_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    form->addRow("设备 cpu 或 0",device); form->addRow("输出根目录",project); form->addRow("本次名称（不得重复）",name);
    layout->addLayout(form);
    fields_={python,data,browse,model,epochs,batch,imgsz,device,project,name};
    auto *buttons=new QHBoxLayout;
    start_=new QPushButton("检查数据并开始训练"); stop_=new QPushButton("停止训练"); stop_->setEnabled(false);
    auto *open=new QPushButton("打开结果目录");
    buttons->addWidget(start_); buttons->addWidget(stop_); buttons->addWidget(open); layout->addLayout(buttons);
    state=new QLabel("就绪 · Qt C++ 界面 / Python YOLO11n 训练"); state->setWordWrap(true); layout->addWidget(state);
    progress=new QProgressBar;progress->setRange(0,100);layout->addWidget(progress);
    auto *results=new QSplitter;
    metrics=new QTableWidget(0,6);metrics->setHorizontalHeaderLabels({"轮次","box loss","cls loss","Precision","Recall","mAP50"});
    metrics->setEditTriggers(QAbstractItemView::NoEditTriggers);metrics->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    resultImage=new ResultImage;resultImage->setMinimumHeight(140);resultImage->setText("训练完成后显示曲线图");
    results->addWidget(metrics);results->addWidget(resultImage);results->setStretchFactor(0,2);results->setStretchFactor(1,2);layout->addWidget(results,1);
    log=new QPlainTextEdit; log->setReadOnly(true); log->setMaximumBlockCount(5000);log->setMaximumHeight(120); layout->addWidget(log);
    connect(start_,&QPushButton::clicked,this,[this]{startTraining();});
    connect(stop_,&QPushButton::clicked,this,&Training::stop);
    connect(open,&QPushButton::clicked,this,[this] {
        auto folder=QFileInfo::exists(run) ? run : project->text();
        if (QDir(folder).exists()) QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&process,&QProcess::readyReadStandardOutput,this,&Training::readOutput);
    connect(&process,&QProcess::finished,this,&Training::finish);
    connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        appendLog("\n进程错误："+process.errorString()+"\n");
        if (e==QProcess::FailedToStart) finish(-1,QProcess::CrashExit);
    });
    killTimer_.setSingleShot(true);
    connect(&killTimer_,&QTimer::timeout,this,[this]{killWorkerTree(process);});
}
void Training::busy(bool value) {
    start_->setEnabled(!value); stop_->setEnabled(value);
    for (auto *field:fields_) field->setEnabled(!value);
}
bool Training::startTraining() {
    if (running()) return false;
    if (readyToTrain && !readyToTrain()) { QMessageBox::warning(this,"标注进行中","请先在LabelMe保存并关闭窗口，等待标签同步完成。"); return false; }
    QString error;
    if (!QFileInfo::exists(data->text())) error="数据集YAML不存在";
    else if (imgsz->value()%32) error="图像尺寸必须是32的倍数";
    else if (!QRegularExpression("^(cpu|[0-9]+)$").match(device->text()).hasMatch()) error="设备应为cpu或GPU编号0";
    else if (!QRegularExpression("^[A-Za-z0-9_-]+$").match(name->text()).hasMatch()) error="名称仅允许字母、数字、下划线和连字符";
    else if (python->text().isEmpty()) error="请选择安装了Ultralytics的Python环境";
    run=QDir(project->text()).absoluteFilePath(name->text());
    if (error.isEmpty() && QFileInfo::exists(run)) error="结果目录已存在，请修改本次名称";
    if (!error.isEmpty()) { QMessageBox::warning(this,"参数检查失败",error); return false; }
    if (!QDir().mkpath(QFileInfo(run).absolutePath())) { QMessageBox::warning(this,"无法创建目录",run); return false; }
    logFile_.setFileName(run+".console.log");
    if (!logFile_.open(QIODevice::WriteOnly|QIODevice::Truncate)) { QMessageBox::warning(this,"日志无法保存",logFile_.errorString()); return false; }
    QStringList args={"-u",root_+"/train_worker.py","--data",QFileInfo(data->text()).absoluteFilePath(),"--model",model->text(),
        "--epochs",QString::number(epochs->value()),"--batch",QString::number(batch->value()),"--imgsz",QString::number(imgsz->value()),
        "--device",device->text(),"--project",QFileInfo(project->text()).absoluteFilePath(),"--name",name->text()};
    startCommand(python->text(),args,true); return true;
}
void Training::startCommand(const QString &program,const QStringList &arguments,bool protocol) {
    decoder_=QStringDecoder(QStringDecoder::Utf8); stopping=false;
    stream_.reset();expectDone_=protocol;doneSeen_=false;metrics->setRowCount(0);progress->setRange(0,100);progress->setValue(0);resultImage->resetImage();
    log->clear(); state->setText("正在检查数据并训练…"); busy(true);
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8","1"); env.insert("PYTHONUNBUFFERED","1");
    QDir().mkpath(root_+"/.ultralytics"); env.insert("YOLO_CONFIG_DIR",root_+"/.ultralytics");
    // Python training must not inherit native Qt plug-in search paths.
    env.remove("QT_PLUGIN_PATH"); env.remove("QT_QPA_PLATFORM_PLUGIN_PATH");
    process.setProcessEnvironment(env); process.setWorkingDirectory(root_);
    process.start(program,arguments);
}
void Training::appendLog(const QString &text) {
    if (text.isEmpty()) return;
    if (logFile_.isOpen()) { logFile_.write(text.toUtf8()); logFile_.flush(); }
    QString display=text;
    display.remove(QRegularExpression("\x1b\\[[0-?]*[ -/]*[@-~]")); display.replace('\r','\n');
    auto cursor=log->textCursor(); cursor.movePosition(QTextCursor::End); cursor.insertText(display); log->setTextCursor(cursor);
    for(const auto &event:stream_.feed(text))handleEvent(event);
    emit outputReceived(text);
}
void Training::handleEvent(const QJsonObject &event) {
    const auto type=event.value("event").toString();
    if(type=="train_batch"||type=="train_epoch") {
        int epoch=event.value("epoch").toInt(),epochsTotal=event.value("epochs").toInt();
        if(epoch>0&&epoch<=10000){
            if(metrics->rowCount()<epoch)metrics->setRowCount(epoch);
            metrics->setItem(epoch-1,0,new QTableWidgetItem(QString::number(epoch)));
            auto values=event.value(type=="train_batch"?"losses":"metrics").toObject();
            if(type=="train_batch"){
                metrics->setItem(epoch-1,1,new QTableWidgetItem(QString::number(values.value("box_loss").toDouble(),'f',4)));
                metrics->setItem(epoch-1,2,new QTableWidgetItem(QString::number(values.value("cls_loss").toDouble(),'f',4)));
                int batch=event.value("batch").toInt(),batches=event.value("batches").toInt();
                progress->setRange(0,qMax(1,epochsTotal)*1000);progress->setValue((epoch-1)*1000+(batches>0?batch*1000/batches:0));
                state->setText(QString("第%1/%2轮，第%3/%4批 | box=%5 cls=%6 dfl=%7")
                    .arg(epoch).arg(epochsTotal).arg(batch).arg(batches)
                    .arg(values.value("box_loss").toDouble(),0,'f',4).arg(values.value("cls_loss").toDouble(),0,'f',4).arg(values.value("dfl_loss").toDouble(),0,'f',4));
            }else{
                QStringList keys={"metrics/precision(B)","metrics/recall(B)","metrics/mAP50(B)"};
                for(int c=0;c<keys.size();++c)if(values.contains(keys[c]))metrics->setItem(epoch-1,c+3,new QTableWidgetItem(QString::number(values.value(keys[c]).toDouble(),'f',4)));
                progress->setRange(0,qMax(1,epochsTotal)*1000);progress->setValue(epoch*1000);metrics->scrollToBottom();
            }
        }
    }else if(type=="done"){
        doneSeen_=true;progress->setRange(0,100);progress->setValue(100);
        resultImage->showFile(event.value("image").toString());
        auto weights=event.value("best").toString();if(QFileInfo::exists(weights))emit modelReady(weights);
    }else if(type=="error")state->setText("错误："+event.value("message").toString());
    else if(type=="stopped")stopping=true;
    emit eventReceived(event);
}
void Training::readOutput() { appendLog(decoder_(process.readAllStandardOutput())); }
void Training::stop() {
    if (!running()) return;
    stopping=true; state->setText("正在停止；3秒后仍未退出则强制结束…"); stop_->setEnabled(false);
    requestWorkerStop(process); killTimer_.start(3000);
}
void Training::finish(int code,QProcess::ExitStatus status) {
    killTimer_.stop(); readOutput();for(const auto &event:stream_.feed("\n"))handleEvent(event);busy(false);
    bool success=!stopping && code==0 && status==QProcess::NormalExit && (!expectDone_||doneSeen_);
    QString result=stopping ? "已停止（可能只有部分结果）" : (success ? "训练完成" : QString("训练失败，退出码 %1").arg(code));
    state->setText(result+(run.isEmpty()?QString():" | "+QDir::toNativeSeparators(run)));
    appendLog("\n"+result+"\n"); logFile_.close();
    emit completed(code,success,stopping);
}

Window::Window(const QString &root) {
    setWindowTitle("Bottle Lab · C++ / Python 通信 · INT8 量化与推理"); resize(1280,860);
    tabs=new QTabWidget; annotation=new Annotation(root); training=new Training(root);
    inference=new TaskPanel(root,TaskPanel::Inference);quantization=new TaskPanel(root,TaskPanel::Quantization);int8Inference=new TaskPanel(root,TaskPanel::Int8Inference);
    annotation->canAnnotate=[this]{return !training->running()&&!inference->running()&&!quantization->running()&&!int8Inference->running();};
    training->readyToTrain=[this]{return !annotation->running()&&!inference->running()&&!quantization->running()&&!int8Inference->running();};
    for(auto *panel:{inference,quantization,int8Inference})panel->canStart=[this,panel]{
        return !annotation->running()&&!training->running()&&(panel==inference||!inference->running())&&(panel==quantization||!quantization->running())&&(panel==int8Inference||!int8Inference->running());
    };
    connect(quantization,&TaskPanel::artifactReady,int8Inference->model,&QLineEdit::setText);
    connect(training,&Training::modelReady,this,[this](const QString &path){inference->model->setText(path);quantization->model->setText(path);});
    connect(training->python,&QLineEdit::textChanged,this,[this](const QString &path){for(auto *p:{inference,quantization,int8Inference})p->python->setText(path);});
    tabs->addTab(annotation,"1 LabelMe 标注");tabs->addTab(training,"2 训练与实时指标");tabs->addTab(inference,"3 模型推理");tabs->addTab(quantization,"4 INT8 量化");tabs->addTab(int8Inference,"5 INT8 模型推理");setCentralWidget(tabs);
}
void Window::closeEvent(QCloseEvent *event) {
    if (training->running()||inference->running()||quantization->running()||int8Inference->running()) { QMessageBox::information(this,"任务运行中","请先停止正在运行的训练、量化或推理，等待进程退出后再关闭。"); event->ignore(); }
    else if (annotation->running()) { QMessageBox::information(this,"LabelMe运行中","请先在LabelMe保存并关闭窗口，等待同步完成后再退出。"); event->ignore(); }
    else event->accept();
}
