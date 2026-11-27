#pragma once
#include <QJsonObject>
#include <QList>
#include <QProcess>
#include <QString>

class EventStream {
public:
    QList<QJsonObject> feed(const QString &text);
    void reset() { buffer_.clear(); }
private:
    QString buffer_;
};

void requestWorkerStop(QProcess &process);
void killWorkerTree(QProcess &process);
