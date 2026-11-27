#include "ipc.h"
#include <QJsonDocument>
#include <QTimer>

QList<QJsonObject> EventStream::feed(const QString &text) {
    buffer_+=text;
    QList<QJsonObject> messages;
    qsizetype end;
    const QString marker="@@BOTTLE_EVENT@@";
    while ((end=buffer_.indexOf('\n'))>=0) {
        auto line=buffer_.left(end); buffer_.remove(0,end+1);
        auto start=line.indexOf(marker);
        if (start<0) continue;
        QJsonParseError error;
        auto document=QJsonDocument::fromJson(line.mid(start+marker.size()).trimmed().toUtf8(),&error);
        auto object=document.object();
        if (error.error==QJsonParseError::NoError && document.isObject() &&
            object.value("protocol").toInt()==1 && object.value("event").isString()) messages.append(object);
        else messages.append(QJsonObject{{"event","protocol_error"},{"message","Invalid or unsupported worker event"}});
    }
    if (buffer_.size()>1024*1024) {
        buffer_.clear(); messages.append(QJsonObject{{"event","protocol_error"},{"message","Oversized worker line discarded"}});
    }
    return messages;
}
void requestWorkerStop(QProcess &process) {
    process.write("{\"command\":\"stop\"}\n");
}
void killWorkerTree(QProcess &process) {
    if (process.state()==QProcess::NotRunning) return;
#ifdef Q_OS_WIN
    auto *killer=new QProcess(&process);
    QObject::connect(killer,&QProcess::finished,killer,&QObject::deleteLater);
    killer->start(qEnvironmentVariable("SystemRoot","C:/Windows")+"/System32/taskkill.exe",
                  {"/PID",QString::number(process.processId()),"/T","/F"});
    QTimer::singleShot(1000,&process,[&process]{if(process.state()!=QProcess::NotRunning) process.kill();});
#else
    process.kill();
#endif
}
