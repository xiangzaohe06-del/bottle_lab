#include "window.h"
#include "classroom_smoke.h"
#include <QtWidgets>
#include <QJsonDocument>
#include <QJsonObject>

static QString findRoot(QString path) {
    QDir dir(path);
    for (int i=0;i<5;++i) {
        if (QFileInfo::exists(dir.filePath("train_worker.py"))) return dir.absolutePath();
        if (!dir.cdUp()) break;
    }
    return QDir::currentPath();
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    int fontId=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR","C:/Windows")+"/Fonts/msyh.ttc");
    auto families=QFontDatabase::applicationFontFamilies(fontId);
    app.setFont(QFont(families.isEmpty()?"Microsoft YaHei UI":families.first(),10));
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"project-root","Project root directory","path"});
    parser.addOption({"smoke","Run one real CPU training epoch and save evidence"});
    parser.addOption({"stop-smoke","Stop a real training process and save evidence"});
    parser.addOption({"snapshot","Save annotation and training screenshots then exit"});
    parser.addOption({"open-labelme","Open the sample training directory in the official LabelMe app"});
    parser.addOption({"classroom-smoke","Verify real training, PT inference, INT8 quantization and INT8 inference through the GUI"});
    parser.process(app);
    QString root=parser.isSet("project-root") ? QFileInfo(parser.value("project-root")).absoluteFilePath() : findRoot(QCoreApplication::applicationDirPath());
    if (!QFileInfo::exists(root+"/train_worker.py")) { QMessageBox::critical(nullptr,"项目不完整","找不到train_worker.py，请使用完整项目目录。"); return 1; }
    Window window(root); window.show();
    if(parser.isSet("classroom-smoke")){startClassroomSmoke(window,root,app);return app.exec();}
    const bool smoke=parser.isSet("smoke"), stop=parser.isSet("stop-smoke"), snapshot=parser.isSet("snapshot");
    if (parser.isSet("open-labelme") && !smoke && !stop && !snapshot) {
        QTimer::singleShot(200,&window,[&] {
            if (window.annotation->openFolder(root+"/datasets/bottle/images/train")) window.annotation->launchLabelme();
        });
    }
    if (smoke || stop || snapshot) {
        QDir().mkpath(root+"/evidence");
        QTimer::singleShot(200,&window,[&] {
            window.annotation->openFolder(root+"/datasets/bottle/images/train");
            window.annotation->list->setCurrentRow(1);
            QApplication::processEvents(); window.annotation->canvas->fit();
            window.grab().save(root+"/evidence/cpp_annotation.png");
            window.tabs->setCurrentIndex(1);
            if (snapshot) { window.grab().save(root+"/evidence/cpp_training.png"); app.exit(0); return; }
            window.training->name->setText(QString(stop?"cpp_stop_":"cpp_smoke_")+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
            window.training->imgsz->setValue(160);
            if (!window.training->startTraining()) app.exit(1);
        });
        if (stop) QObject::connect(window.training,&Training::outputReceived,&window,[&](const QString &text) {
            if (text.contains("Starting training") && !window.training->stopping) QTimer::singleShot(0,window.training,&Training::stop);
        });
        QObject::connect(window.training,&Training::completed,&window,[&](int code,bool success,bool stopped) {
            window.grab().save(root+QString(stop?"/evidence/cpp_stopped.png":"/evidence/cpp_training.png"));
            QJsonObject result{{"exit_code",code},{"success",success},{"stopped",stopped},
                               {"run",window.training->run},{"state",window.training->state->text()}};
            QFile file(root+QString(stop?"/evidence/cpp_stop.json":"/evidence/cpp_training.json"));
            if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(result).toJson());
            app.exit((stop?stopped:success)?0:1);
        });
        QTimer::singleShot(180000,&window,[&] {
            if (window.training->running()) window.training->stop();
            QTimer::singleShot(5000,&app,[&]{app.exit(2);});
        });
    }
    return app.exec();
}
