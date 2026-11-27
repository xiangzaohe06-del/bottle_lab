#pragma once
#include "canvas.h"
#include "jobs.h"
#include <QMainWindow>
#include <QProcess>
#include <QTimer>
#include <QFile>
#include <QStringDecoder>
#include <functional>
class QListWidget;
class QLabel;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QPlainTextEdit;
class QTabWidget;

class Annotation : public QWidget {
    Q_OBJECT
public:
    Annotation(const QString &root, QWidget *parent=nullptr);
    bool openFolder(const QString &folder);
    bool launchLabelme();
    bool syncLabels();
    bool running() const { return labelme.state()!=QProcess::NotRunning || bridge.state()!=QProcess::NotRunning; }
    Canvas *canvas;
    QListWidget *list;
    QString current;
    QLineEdit *labelmePython;
    QProcess labelme, bridge;
    std::function<bool()> canAnnotate;
signals:
    void exported(bool success);
    void labelmeStarted();
private:
    void switchImage(int row);
    void busy(bool value);
    void appendLog(const QString &text);
    void startBridge(const QString &action);
    void startLabelme();
    QString root_;
    QString folder_, action_;
    QStringList paths_;
    QLabel *status_;
    QPlainTextEdit *log_;
    QList<QWidget*> controls_;
    QString bridgeOutput_;
    QStringDecoder bridgeDecoder_{QStringDecoder::Utf8}, labelmeDecoder_{QStringDecoder::Utf8};
};

class Training : public QWidget {
    Q_OBJECT
public:
    Training(const QString &root, QWidget *parent=nullptr);
    bool startTraining();
    void stop();
    void startCommand(const QString &program, const QStringList &arguments, bool protocol=false);
    bool running() const { return process.state()!=QProcess::NotRunning; }
    QProcess process;
    QLineEdit *python, *data, *model, *device, *project, *name;
    QSpinBox *epochs, *batch, *imgsz;
    QLabel *state;
    QPlainTextEdit *log;
    QTableWidget *metrics;
    QProgressBar *progress;
    ResultImage *resultImage;
    QString run;
    bool stopping=false;
    std::function<bool()> readyToTrain;
signals:
    void completed(int code, bool success, bool stopped);
    void outputReceived(const QString &text);
    void eventReceived(const QJsonObject &event);
    void modelReady(const QString &path);
private:
    void appendLog(const QString &text);
    void readOutput();
    void finish(int code, QProcess::ExitStatus status);
    void busy(bool value);
    void handleEvent(const QJsonObject &event);
    EventStream stream_;
    bool expectDone_=false,doneSeen_=false;
    QString root_;
    QTimer killTimer_;
    QFile logFile_;
    QStringDecoder decoder_{QStringDecoder::Utf8};
    QList<QWidget*> fields_;
    QPushButton *start_, *stop_;
};

class Window : public QMainWindow {
public:
    explicit Window(const QString &root);
    Annotation *annotation;
    Training *training;
    TaskPanel *inference,*quantization,*int8Inference;
    QTabWidget *tabs;
protected:
    void closeEvent(QCloseEvent *event) override;
};
