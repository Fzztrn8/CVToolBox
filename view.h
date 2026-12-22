#pragma once
#include "roiitem.h"
#include <QtWidgets>
class ImageView : public QGraphicsView {
    Q_OBJECT
    QGraphicsPixmapItem* image;
    RoiItem* item = nullptr;
    RoiSpec original;
    QString mode;
    QVector<QPointF> polygon;
    QPointF anchor;
    QPoint pan;
    bool editing = false, panning = false, drag = false;
    int handle = -1;
    QSize dims;
    QPointF pixel(QPoint p) const { return image->mapFromScene(mapToScene(p)); }
    void setRegion(const RoiSpec& r);
    bool preview(const RoiSpec& r);
    void drawForeground(QPainter*, const QRectF&) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

  public:
    explicit ImageView(QWidget* parent = nullptr);
    void showFrame(ImageFrame f, const RoiSpec& region, bool editable);
    void begin(QString shape);
    void fit();
    void zoomBy(double factor);
  signals:
    void edited(RoiSpec r);
    void status(QString s);
    void rejected(QString s);
};
