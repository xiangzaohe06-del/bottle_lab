#pragma once
#include <QList>
#include <QRectF>
#include <QString>
#include <QSizeF>

QString labelPath(const QString &image);
QList<QRectF> readLabels(const QString &path, QSizeF size);
void writeLabels(const QString &path, const QList<QRectF> &boxes, QSizeF size);
