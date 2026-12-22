#pragma once
#include "core.h"
#include <QGraphicsItem>

// All geometry is expressed in the parent pixmap's pixel coordinates.
class RoiItem : public QGraphicsItem {
  protected:
    RoiSpec spec;
    qreal zoom = 1;
    bool editable;
    virtual QVector<QPointF> handles() const = 0;
    virtual void adjust(RoiSpec& result, int handle, QPointF start, QPointF p) const = 0;
    virtual void drawGuide(QPainter*) const {}

  public:
    RoiItem(RoiSpec r, bool edit, qreal scale, QGraphicsItem* parent);
    static RoiItem* create(const RoiSpec& r, bool edit, qreal scale, QGraphicsItem* parent);
    const RoiSpec& dataSpec() const { return spec; }
    void setSpec(const RoiSpec& r);
    void setZoom(qreal scale);
    int hit(QPointF point) const;
    RoiSpec dragged(const RoiSpec& initial, int handle, QPointF start, QPointF p) const;
    QPainterPath shape() const override;
    QRectF boundingRect() const override;
    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override;
};
