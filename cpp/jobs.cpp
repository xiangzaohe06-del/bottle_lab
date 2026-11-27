#include "jobs.h"
#include <QtWidgets>
#include <QDirIterator>
#include <QJsonArray>
#include <QDesktopServices>
#include <QProcessEnvironment>

ResultImage::ResultImage(QWidget *parent):QLabel(parent) {
    setAlignment(Qt::AlignCenter); setMinimumSize(360,240);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    setStyleSheet("background:#202a36;color:#e6edf3;"); setText("等待推理结果");
}
bool ResultImage::showFile(const QString &path) {
    QPixmap pixmap(path);
    if(pixmap.isNull()) return false;
    original_=pixmap; fileName=path; refresh(); return true;
}
void ResultImage::resetImage(){original_=QPixmap();fileName.clear();clear();setText("等待推理结果");}
void ResultImage::refresh(){if(!original_.isNull())setPixmap(original_.scaled(size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}
void ResultImage::resizeEvent(QResizeEvent *e){QLabel::resizeEvent(e);refresh();}

static QString defaultWeights(const QString &root) {
    auto preferred=root+"/runs/cpp_smoke_20261016_115826/weights/best.pt";
    if(QFileInfo::exists(preferred)) return preferred;
    QDirIterator it(root+"/runs",{"best.pt"},QDir::Files,QDirIterator::Subdirectories);
    if(it.hasNext())return it.next();
    return root+"/yolo11n.pt";
}
static QString defaultInt8(const QString &root) {
    QDirIterator it(root+"/runs/quantization",{"model.int8.onnx"},QDir::Files,QDirIterator::Subdirectories);
    QString path; QDateTime latest;
    while(it.hasNext()){auto p=it.next();auto modified=QFileInfo(p).lastModified();if(path.isEmpty()||modified>latest){path=p;latest=modified;}}
    return path;
}
static QSpinBox *number(int min,int max,int value,int step=1){auto *s=new QSpinBox;s->setRange(min,max);s->setValue(value);s->setSingleStep(step);return s;}
TaskPanel::TaskPanel(const QString &root,Kind kind,QWidget *parent):QWidget(parent),root_(root),kind_(kind) {
    auto *layout=new QVBoxLayout(this); auto *form=new QFormLayout;
    python=new QLineEdit(root+"/.venv/Scripts/python.exe"); form->addRow("Python环境",python);
    model=new QLineEdit(kind==Int8Inference?defaultInt8(root):defaultWeights(root));
    auto *modelRow=new QHBoxLayout;modelRow->addWidget(model);auto *browseModel=new QPushButton("选择模型");modelRow->addWidget(browseModel);
    form->addRow(kind==Int8Inference?"INT8 ONNX模型":"模型 .pt / .onnx",modelRow);
    connect(browseModel,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,"选择模型",root_,kind_==Int8Inference?"ONNX (*.onnx)":"Models (*.pt *.onnx)");if(!p.isEmpty())model->setText(p);});
    source=new QLineEdit(root+"/datasets/bottle/images/val"); auto *sourceRow=new QHBoxLayout;sourceRow->addWidget(source);
    auto *fileButton=new QPushButton("图片/视频");auto *folderButton=new QPushButton("目录");sourceRow->addWidget(fileButton);sourceRow->addWidget(folderButton);
    form->addRow(kind==Quantization?"量化后推理来源":"推理来源 / 摄像头0",sourceRow);
    connect(fileButton,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,"选择图片或视频",root_,"Media (*.jpg *.jpeg *.png *.bmp *.webp *.mp4 *.avi *.mov *.mkv *.wmv)");if(!p.isEmpty())source->setText(p);});
    connect(folderButton,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getExistingDirectory(this,"选择图片目录",root_);if(!p.isEmpty())source->setText(p);});
    data=new QLineEdit(root+"/datasets/bottle/data.yaml");auto *dataRow=new QHBoxLayout;dataRow->addWidget(data);auto *dataButton=new QPushButton("选择YAML");dataRow->addWidget(dataButton);
    if(kind==Quantization){form->addRow("校准数据集（只用train）",dataRow);}else{data->setParent(this);dataButton->setParent(this);data->hide();dataButton->hide();delete dataRow;}
    connect(dataButton,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,"校准数据集",root_,"YAML (*.yaml *.yml)");if(!p.isEmpty())data->setText(p);});
    project=new QLineEdit(root+(kind==Quantization?"/runs/quantization":"/runs/inference"));
    name=new QLineEdit(QString(kind==Quantization?"int8_":kind==Int8Inference?"int8_predict_":"predict_")+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    form->addRow("输出根目录",project);form->addRow("本次名称（不得重复）",name);
    auto *parameters=new QHBoxLayout;
    imgsz=number(32,2048,160,32); samples=number(1,5000,32);maxFrames=number(1,10000,300);device=new QLineEdit("cpu");device->setMaximumWidth(90);
    confidence=new QDoubleSpinBox;confidence->setRange(.001,1);confidence->setDecimals(3);confidence->setSingleStep(.05);confidence->setValue(.25);
    iou=new QDoubleSpinBox;iou->setRange(.01,1);iou->setSingleStep(.05);iou->setValue(.45);
    parameters->addWidget(new QLabel("尺寸"));parameters->addWidget(imgsz);parameters->addWidget(new QLabel("置信度"));parameters->addWidget(confidence);
    parameters->addWidget(new QLabel("IoU"));parameters->addWidget(iou);parameters->addWidget(new QLabel("最多帧数"));parameters->addWidget(maxFrames);
    if(kind==Quantization){parameters->addWidget(new QLabel("校准张数上限"));parameters->addWidget(samples);device->setParent(this);device->hide();}
    else{parameters->addWidget(new QLabel("PT设备"));parameters->addWidget(device);samples->setParent(this);samples->hide();}
    form->addRow(parameters);layout->addLayout(form);
    auto *note=new QLabel(kind==Quantization?"方案：静态INT8 QDQ（Conv/MatMul），真实训练图片校准。量化后自动进行推理预览；校准样本少，结果仅用于流程演示。":"图片/目录逐张显示，视频逐帧显示；摄像头填0。ONNX使用模型固定尺寸和CPU；只显示bottle目标。");
    note->setWordWrap(true);layout->addWidget(note);
    auto *buttons=new QHBoxLayout;start_=new QPushButton(kind==Quantization?"开始量化并预览INT8推理":"开始推理");stop_=new QPushButton("停止");stop_->setEnabled(false);auto *open=new QPushButton("打开结果目录");
    buttons->addWidget(start_);buttons->addWidget(stop_);buttons->addWidget(open);layout->addLayout(buttons);
    state=new QLabel("就绪");state->setWordWrap(true);layout->addWidget(state);
    progress=new QProgressBar;progress->setRange(0,100);layout->addWidget(progress);
    summary=new QLabel("结果将在运行后显示");summary->setWordWrap(true);layout->addWidget(summary);
    auto *split=new QSplitter;image=new ResultImage;detections=new QTableWidget(0,6);
    detections->setHorizontalHeaderLabels({"类别","置信度","x1","y1","x2","y2"});detections->setEditTriggers(QAbstractItemView::NoEditTriggers);
    detections->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    split->addWidget(image);split->addWidget(detections);split->setStretchFactor(0,3);split->setStretchFactor(1,2);layout->addWidget(split,1);
    log=new QPlainTextEdit;log->setReadOnly(true);log->setMaximumBlockCount(5000);log->setMaximumHeight(130);layout->addWidget(log);
    fields_={python,model,browseModel,source,fileButton,folderButton,data,dataButton,project,name,imgsz,confidence,iou,maxFrames,samples,device};
    connect(start_,&QPushButton::clicked,this,[this]{begin();});connect(stop_,&QPushButton::clicked,this,&TaskPanel::stop);
    connect(open,&QPushButton::clicked,this,[this]{auto p=QFileInfo::exists(run)?run:project->text();if(QDir(p).exists())QDesktopServices::openUrl(QUrl::fromLocalFile(p));});
    process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&process,&QProcess::readyReadStandardOutput,this,&TaskPanel::readOutput);
    connect(&process,&QProcess::finished,this,&TaskPanel::finish);
    connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){lastError_=process.errorString();appendLog(lastError_+"\n");if(error==QProcess::FailedToStart)finish(-1,QProcess::CrashExit);});
    killTimer_.setSingleShot(true);connect(&killTimer_,&QTimer::timeout,this,[this]{killWorkerTree(process);});
}
bool TaskPanel::begin() {
    if(running())return false;
    QString error;
    if(canStart&&!canStart())error="请先结束其他训练、标注、量化或推理任务";
    else if(!QFileInfo::exists(model->text()))error="模型文件不存在";
    else if(!QFileInfo::exists(python->text()))error="Python环境不存在";
    else if(source->text()!="0"&&!QFileInfo::exists(source->text()))error="推理来源不存在";
    else if(!QRegularExpression("^[A-Za-z0-9_-]+$").match(name->text()).hasMatch())error="名称仅允许字母、数字、下划线和连字符";
    else if(imgsz->value()%32)error="尺寸应为32的倍数";
    else if(kind_==Quantization&&!QFileInfo::exists(data->text()))error="校准数据YAML不存在";
    else if(kind_==Int8Inference&&QFileInfo(model->text()).suffix().toLower()!="onnx")error="请选择INT8 ONNX模型";
    run=QDir(project->text()).absoluteFilePath(name->text());
    if(error.isEmpty()&&QFileInfo::exists(run))error="本次结果目录已存在，请修改名称";
    if(!error.isEmpty()){QMessageBox::warning(this,"无法开始",error);return false;}
    if(!QDir().mkpath(QFileInfo(run).absolutePath())){QMessageBox::warning(this,"无法创建目录",run);return false;}
    logFile_.setFileName(run+".console.log");if(!logFile_.open(QIODevice::WriteOnly|QIODevice::Truncate)){QMessageBox::warning(this,"无法保存日志",logFile_.errorString());return false;}
    QStringList args={"-u",root_+(kind_==Quantization?"/quantize_worker.py":"/infer_worker.py"),"--weights",QFileInfo(model->text()).absoluteFilePath(),"--source",source->text(),"--output",run,
        "--imgsz",QString::number(imgsz->value()),"--conf",QString::number(confidence->value()),"--iou",QString::number(iou->value()),"--max-frames",QString::number(maxFrames->value())};
    if(kind_==Quantization)args<<"--data"<<QFileInfo(data->text()).absoluteFilePath()<<"--samples"<<QString::number(samples->value());
    else{args<<"--device"<<device->text();if(kind_==Int8Inference)args<<"--require-int8";}
    startCommand(python->text(),args);return true;
}
void TaskPanel::startCommand(const QString &program,const QStringList &arguments) {
    stream_.reset();decoder_=QStringDecoder(QStringDecoder::Utf8);doneSeen=false;stopping=false;lastError_.clear();
    log->clear();detections->setRowCount(0);image->resetImage();summary->setText("运行中…");progress->setRange(0,100);progress->setValue(0);state->setText("正在启动Python…");busy(true);
    auto env=QProcessEnvironment::systemEnvironment();env.insert("PYTHONUTF8","1");env.insert("PYTHONUNBUFFERED","1");env.insert("YOLO_CONFIG_DIR",root_+"/.ultralytics");
    env.remove("QT_PLUGIN_PATH");env.remove("QT_QPA_PLATFORM_PLUGIN_PATH");
    process.setProcessEnvironment(env);process.setWorkingDirectory(root_);process.start(program,arguments);
}
void TaskPanel::busy(bool value){start_->setEnabled(!value);stop_->setEnabled(value);for(auto *w:fields_)w->setEnabled(!value);}
void TaskPanel::readOutput(){appendLog(decoder_(process.readAllStandardOutput()));}
void TaskPanel::appendLog(const QString &text) {
    if(text.isEmpty())return;
    if(logFile_.isOpen()){logFile_.write(text.toUtf8());logFile_.flush();}
    QString display=text;display.remove(QRegularExpression("\x1b\\[[0-?]*[ -/]*[@-~]"));display.replace('\r','\n');
    auto cursor=log->textCursor();cursor.movePosition(QTextCursor::End);cursor.insertText(display);log->setTextCursor(cursor);
    for(const auto &event:stream_.feed(text))handleEvent(event);
}
void TaskPanel::handleEvent(const QJsonObject &event) {
    auto type=event.value("event").toString();
    if(type=="progress"){
        int total=event.value("total").toInt();progress->setRange(0,total>0?total:0);progress->setValue(event.value("current").toInt());state->setText(event.value("message").toString());
    }else if(type=="frame"){
        auto path=event.value("image").toString();if(!image->showFile(path))lastError_="无法载入结果图片："+path;
        auto boxes=event.value("detections").toArray();detections->setRowCount(boxes.size());
        for(int row=0;row<boxes.size();++row){auto d=boxes[row].toObject();auto xy=d.value("xyxy").toArray();detections->setItem(row,0,new QTableWidgetItem(d.value("label").toString()));detections->setItem(row,1,new QTableWidgetItem(QString::number(d.value("confidence").toDouble(),'f',3)));for(int c=0;c<4;++c)detections->setItem(row,c+2,new QTableWidgetItem(QString::number(xy[c].toDouble(),'f',1)));}
        int total=event.value("total").toInt(),index=event.value("index").toInt();progress->setRange(0,total>0?total:0);progress->setValue(index);
        state->setText(QString("第%1帧%2 | bottle: %3 | 模型推理 %4 ms | 本帧总耗时 %5 ms")
            .arg(index).arg(total>0?" / "+QString::number(total):QString()).arg(boxes.size())
            .arg(event.value("inference_ms").toDouble(),0,'f',2).arg(event.value("end_to_end_ms").toDouble(),0,'f',2));
    }else if(type=="quantization_report"){
        summary->setText(QString("ONNX FP32：%1 MB → INT8：%2 MB（%3%） | 同线程CPU模型耗时：FP32 %4 ms，INT8 %5 ms。此测量不含预处理/NMS；不保证提速或精度。")
            .arg(event.value("fp32_bytes").toDouble()/1e6,0,'f',2).arg(event.value("int8_bytes").toDouble()/1e6,0,'f',2)
            .arg(event.value("size_ratio_int8_to_fp32").toDouble()*100,0,'f',1).arg(event.value("fp32_mean_ms").toDouble(),0,'f',2).arg(event.value("int8_mean_ms").toDouble(),0,'f',2));
    }else if(type=="artifact"&&event.value("kind")=="int8_model")emit artifactReady(event.value("path").toString());
    else if(type=="done"){
        doneSeen=true;progress->setRange(0,100);progress->setValue(100);
        if(kind_!=Quantization)summary->setText(QString("完成：%1帧，%2个bottle目标 | 平均模型推理 %3 ms | %4").arg(event.value("frames").toInt()).arg(event.value("detections").toInt()).arg(event.value("mean_inference_ms").toDouble(),0,'f',2).arg(run));
    }else if(type=="error"||type=="protocol_error"){lastError_=event.value("message").toString();state->setText("错误："+lastError_);}
    else if(type=="warning")state->setText(event.value("message").toString());
    else if(type=="stopped")stopping=true;
    emit eventReceived(event);
}
void TaskPanel::stop(){if(!running())return;stopping=true;stop_->setEnabled(false);state->setText("请求停止，3秒未响应将结束进程树…");requestWorkerStop(process);killTimer_.start(3000);}
void TaskPanel::finish(int code,QProcess::ExitStatus status){
    killTimer_.stop();readOutput();for(const auto &event:stream_.feed("\n"))handleEvent(event);busy(false);bool success=!stopping&&code==0&&status==QProcess::NormalExit&&doneSeen&&lastError_.isEmpty();
    state->setText((stopping?"已停止（可能只有部分结果）":success?"任务完成":QString("任务失败（退出码%1） %2").arg(code).arg(lastError_))+(run.isEmpty()?QString():" | "+run));
    logFile_.close();emit completed(success,stopping);
}
