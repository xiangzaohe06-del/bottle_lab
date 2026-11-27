#pragma once
#include "ipc.h"
#include <QWidget>
#include <QLabel>
#include <QPixmap>
#include <QProcess>
#include <QFile>
#include <QStringDecoder>
#include <QTimer>
#include <functional>
class QLineEdit;
class QSpinBox;
class QDoubleSpinBox;
class QPlainTextEdit;
class QTableWidget;
class QProgressBar;
class QPushButton;

class ResultImage : public QLabel {
public:
    explicit ResultImage(QWidget *parent=nullptr);
    bool showFile(const QString &path);
    void resetImage();
    QString fileName;
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    QPixmap original_;
    void refresh();
};

class TaskPanel : public QWidget {
    Q_OBJECT
public:
    enum Kind { Inference, Quantization, Int8Inference };
    TaskPanel(const QString &root, Kind kind, QWidget *parent=nullptr);
    bool begin();
    void stop();
    bool running() const { return process.state()!=QProcess::NotRunning; }
    void startCommand(const QString &program,const QStringList &arguments);
    QProcess process;
    QLineEdit *python,*model,*source,*data,*project,*name,*device;
    QSpinBox *imgsz,*samples,*maxFrames;
    QDoubleSpinBox *confidence,*iou;
    QPlainTextEdit *log;
    QTableWidget *detections;
    QProgressBar *progress;
    QLabel *state,*summary;
    ResultImage *image;
    QString run;
    bool stopping=false,doneSeen=false;
    std::function<bool()> canStart;
signals:
    void completed(bool success,bool stopped);
    void eventReceived(const QJsonObject &event);
    void artifactReady(const QString &path);
private:
    void busy(bool value);
    void readOutput();
    void appendLog(const QString &text);
    void handleEvent(const QJsonObject &event);
    void finish(int code,QProcess::ExitStatus status);
    QString root_,lastError_;
    Kind kind_;
    EventStream stream_;
    QStringDecoder decoder_{QStringDecoder::Utf8};
    QFile logFile_;
    QTimer killTimer_;
    QList<QWidget*> fields_;
    QPushButton *start_,*stop_;
};
