#pragma once
#include "core.h"
#include <QtWidgets>
class View : public QGraphicsView {
    Q_OBJECT
    QGraphicsPixmapItem* image;
    Json roi, original;
    QString mode;
    QVector<QPointF> polygon;
    QPointF anchor;
    QPoint pan;
    bool editing = false, panning = false, drag = false;
    int handle = -1;
    QSize dims;
    QVector<QPointF> handles() const;
    void preview(Json r);
    void drawForeground(QPainter*, const QRectF&) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

  public:
    View();
    void showFrame(Frame f, Json r, bool editable);
    void begin(QString shape);
    void fit();
  signals:
    void edited(Json r);
    void status(QString s);
};
