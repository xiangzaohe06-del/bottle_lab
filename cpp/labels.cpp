#include "labels.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <cmath>
#include <stdexcept>

static void fail(const QString &message) { throw std::runtime_error(message.toUtf8().constData()); }
static void checkSize(QSizeF s) {
    if (!std::isfinite(s.width()) || !std::isfinite(s.height()) || s.isEmpty()) fail("Invalid image size");
}

QString labelPath(const QString &image) {
    QFileInfo info(image);
    QString parentPath = info.absolutePath();
    QString relative = info.completeBaseName() + ".txt";
    while (true) {
        QDir parent(parentPath);
        if (parent.dirName() == "images") {
            return QDir::cleanPath(parent.filePath("../labels/" + relative));
        }
        if (parent.isRoot()) break;
        relative = parent.dirName() + "/" + relative;
        const QString next=QDir::cleanPath(parentPath+"/..");
        if (next==parentPath) break;
        parentPath=next;
    }
    return info.absoluteDir().filePath("labels/" + info.completeBaseName() + ".txt");
}

QList<QRectF> readLabels(const QString &path, QSizeF size) {
    checkSize(size);
    QFile file(path);
    if (!file.exists()) return {};
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) fail(file.errorString());
    QTextStream stream(&file);
    QList<QRectF> result;
    int lineNumber = 0;
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        ++lineNumber;
        if (line.isEmpty()) continue;
        const auto fields = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        bool valid = fields.size() == 5 && fields[0] == "0";
        double v[4] = {};
        if (valid) for (int i=0; i<4; ++i) {
            bool ok = false;
            v[i] = fields[i+1].toDouble(&ok);
            valid = valid && ok && std::isfinite(v[i]);
        }
        const double x = v[0]-v[2]/2, y=v[1]-v[3]/2;
        valid = valid && v[2]>0 && v[2]<=1 && v[3]>0 && v[3]<=1 &&
                x>=-1e-6 && y>=-1e-6 && x+v[2]<=1.000001 && y+v[3]<=1.000001;
        if (!valid) fail(QString("%1:%2: invalid single-class YOLO label").arg(path).arg(lineNumber));
        result.append(QRectF(QPointF(qMax(0.0,x)*size.width(), qMax(0.0,y)*size.height()),
                             QPointF(qMin(1.0,x+v[2])*size.width(), qMin(1.0,y+v[3])*size.height())));
    }
    return result;
}

void writeLabels(const QString &path, const QList<QRectF> &boxes, QSizeF size) {
    checkSize(size);
    QString content;
    for (const QRectF &box : boxes) {
        if (!std::isfinite(box.x()) || !std::isfinite(box.y()) ||
            !std::isfinite(box.width()) || !std::isfinite(box.height()) || box.isEmpty()) fail("Invalid box");
        const auto r = box.intersected(QRectF(QPointF(), size));
        if (r.isEmpty()) fail("Box is outside image");
        content += QString("0 %1 %2 %3 %4\n")
            .arg(r.center().x()/size.width(),0,'f',8).arg(r.center().y()/size.height(),0,'f',8)
            .arg(r.width()/size.width(),0,'f',8).arg(r.height()/size.height(),0,'f',8);
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) fail("Cannot create label directory");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content.toUtf8()) != content.toUtf8().size() || !file.commit())
        fail("Cannot save label: " + file.errorString());
}
