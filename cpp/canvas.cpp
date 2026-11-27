#include "canvas.h"
#include <QGraphicsScene>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include <QPen>

// LabelMe performs all annotation editing. This canvas is a read-only preview.
BoxItem::BoxItem(QRectF r, QSizeF b) : QGraphicsRectItem(r) {
    Q_UNUSED(b);
    setPen(QPen(QColor("#00e69a"),2));
    setBrush(QColor(0,230,154,30));
    setZValue(1);
}
Canvas::Canvas(QWidget *parent) : QGraphicsView(parent) {
    setScene(new QGraphicsScene(this));
    setRenderHint(QPainter::Antialiasing);
    setTransformationAnchor(AnchorUnderMouse);
    setBackgroundBrush(QColor("#202a36"));
    setMinimumSize(400,300);
}
void Canvas::load(const QPixmap &p, const QList<QRectF> &boxes) {
    scene()->clear(); panning_=false;
    bounds_=QRectF(p.rect());
    if (!p.isNull()) scene()->addPixmap(p);
    setSceneRect(bounds_);
    for (const auto &box: boxes) scene()->addItem(new BoxItem(box,bounds_.size()));
    fit();
}
void Canvas::fit() { if (!bounds_.isEmpty()) fitInView(bounds_,Qt::KeepAspectRatio); }
QList<QRectF> Canvas::boxes() const {
    QList<QRectF> result;
    for (auto *item:scene()->items()) if (item->type()==BoxItem::Type)
        result.append(item->mapRectToScene(static_cast<BoxItem*>(item)->rect()));
    return result;
}
void Canvas::wheelEvent(QWheelEvent *e) {
    double f=e->angleDelta().y()>0 ? 1.2 : 1/1.2;
    if (transform().m11()*f>=0.02 && transform().m11()*f<=30) scale(f,f);
    e->accept();
}
void Canvas::mousePressEvent(QMouseEvent *e) {
    if (e->button()==Qt::MiddleButton) { panning_=true; pan_=e->position(); e->accept(); return; }
    QGraphicsView::mousePressEvent(e);
}
void Canvas::mouseMoveEvent(QMouseEvent *e) {
    if (panning_) {
        QPointF delta=e->position()-pan_;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value()-qRound(delta.x()));
        verticalScrollBar()->setValue(verticalScrollBar()->value()-qRound(delta.y()));
        pan_=e->position(); return;
    }
    QGraphicsView::mouseMoveEvent(e);
}
void Canvas::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button()==Qt::MiddleButton) { panning_=false; return; }
    QGraphicsView::mouseReleaseEvent(e);
}
