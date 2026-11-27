#pragma once
#include <QGraphicsView>
#include <QGraphicsRectItem>
#include <QPixmap>

class BoxItem : public QGraphicsRectItem {
public:
    enum { Type = UserType + 1 };
    BoxItem(QRectF rect, QSizeF bounds);
    int type() const override { return Type; }
};

class Canvas : public QGraphicsView {
    Q_OBJECT
public:
    explicit Canvas(QWidget *parent=nullptr);
    void load(const QPixmap &pixmap, const QList<QRectF> &boxes);
    QList<QRectF> boxes() const;
    QSizeF imageSize() const { return bounds_.size(); }
    void fit();
protected:
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
private:
    QRectF bounds_;
    bool panning_=false;
    QPointF pan_;
};
