#include "roiitem.h"
#include <QPainter>
#include <QPainterPathStroker>
namespace {
QPointF rotatePoint(QPointF p, double deg) {
    return QTransform().rotate(deg).map(p);
}
class RectRoiItem : public RoiItem {
  public:
    using RoiItem::RoiItem;

  protected:
    QVector<QPointF> handles() const override {
        QVector<QPointF> pts;
        auto center = spec.path().boundingRect().center();
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (i || j)
                    pts << center +
                               rotatePoint({j * spec.width / 2, i * spec.height / 2}, spec.angleDeg);
        return pts;
    }
    void adjust(RoiSpec& r, int h, QPointF, QPointF p) const override {
        auto center = r.path().boundingRect().center();
        QPointF d = rotatePoint(p - center, -r.angleDeg);
        if (h != 1 && h != 6)
            r.width = 2 * qAbs(d.x());
        if (h != 3 && h != 4)
            r.height = 2 * qAbs(d.y());
        if (r.shapeType == "rect") {
            r.x = center.x() - r.width / 2;
            r.y = center.y() - r.height / 2;
        }
    }
};
class RotatedRectRoiItem final : public RectRoiItem {
  public:
    using RectRoiItem::RectRoiItem;
    QVector<QPointF> handles() const override {
        auto pts = RectRoiItem::handles();
        pts << QPointF(spec.cx, spec.cy) + rotatePoint({0, -spec.height / 2 - 22 / zoom}, spec.angleDeg);
        return pts;
    }
    void adjust(RoiSpec& r, int h, QPointF start, QPointF p) const override {
        if (h == 8)
            r.angleDeg = 90 - QLineF({r.cx, r.cy}, p).angle();
        else
            RectRoiItem::adjust(r, h, start, p);
    }
    void drawGuide(QPainter* painter) const override {
        auto pts = handles();
        painter->drawLine(pts[1], pts.last());
    }
};
class CircleRoiItem final : public RoiItem {
  public:
    using RoiItem::RoiItem;
    QVector<QPointF> handles() const override {
        return {{spec.cx + spec.radius, spec.cy}, {spec.cx, spec.cy - spec.radius}};
    }
    void adjust(RoiSpec& r, int, QPointF, QPointF p) const override {
        r.radius = QLineF({r.cx, r.cy}, p).length();
    }
};
class EllipseRoiItem final : public RoiItem {
  public:
    using RoiItem::RoiItem;
    QVector<QPointF> handles() const override {
        return {{spec.cx + spec.rx, spec.cy}, {spec.cx, spec.cy - spec.ry}};
    }
    void adjust(RoiSpec& r, int h, QPointF, QPointF p) const override {
        if (h == 0)
            r.rx = qAbs(p.x() - r.cx);
        else
            r.ry = qAbs(p.y() - r.cy);
    }
};
class PolygonRoiItem final : public RoiItem {
  public:
    using RoiItem::RoiItem;
    QVector<QPointF> handles() const override {
        auto pts = spec.points;
        pts << spec.path().boundingRect().bottomRight() + QPointF(14, 14) / zoom;
        return pts;
    }
    void adjust(RoiSpec& r, int h, QPointF start, QPointF p) const override {
        if (h < r.points.size()) {
            r.points[h] = p;
            return;
        }
        auto c = r.path().boundingRect().center();
        double scale = QLineF(c, p).length() / qMax(.01, QLineF(c, start).length());
        for (auto& v : r.points)
            v = c + (v - c) * scale;
    }
};
} // namespace
RoiItem* RoiItem::create(const RoiSpec& r, bool edit, qreal scale, QGraphicsItem* parent) {
    if (!r.enabled)
        return nullptr;
    if (r.shapeType == "rect")
        return new RectRoiItem(r, edit, scale, parent);
    if (r.shapeType == "rotated")
        return new RotatedRectRoiItem(r, edit, scale, parent);
    if (r.shapeType == "ellipse")
        return new EllipseRoiItem(r, edit, scale, parent);
    if (r.shapeType == "circle")
        return new CircleRoiItem(r, edit, scale, parent);
    if (r.shapeType == "polygon")
        return new PolygonRoiItem(r, edit, scale, parent);
    return nullptr;
}
RoiItem::RoiItem(RoiSpec r, bool edit, qreal scale, QGraphicsItem* parent)
    : QGraphicsItem(parent), spec(r), zoom(scale), editable(edit) {
    setFlag(ItemIsSelectable, edit);
    setSelected(edit);
}
void RoiItem::setSpec(const RoiSpec& r) {
    prepareGeometryChange();
    spec = r;
    update();
}
void RoiItem::setZoom(qreal scale) {
    prepareGeometryChange();
    zoom = scale;
    update();
}
QPainterPath RoiItem::shape() const {
    auto area = spec.path();
    QPainterPathStroker stroke;
    stroke.setWidth(2 / zoom);
    area = area.united(stroke.createStroke(area));
    if (editable) {
        for (auto h : handles()) {
            QPainterPath point;
            point.addEllipse(h, 8 / zoom, 8 / zoom);
            area = area.united(point);
        }
    }
    return area;
}
QRectF RoiItem::boundingRect() const {
    double margin = (editable ? 34 : 2) / zoom;
    return spec.path().boundingRect().adjusted(-margin, -margin, margin, margin);
}
int RoiItem::hit(QPointF p) const {
    if (!editable)
        return -2;
    auto pts = handles();
    for (int i = 0; i < pts.size(); ++i)
        if (QLineF(pts[i], p).length() * zoom < 8)
            return i;
    return shape().contains(p) ? -1 : -2;
}
RoiSpec RoiItem::dragged(const RoiSpec& initial, int h, QPointF start, QPointF point) const {
    RoiSpec r = initial;
    if (h >= 0)
        adjust(r, h, start, point);
    else {
        auto d = point - start;
        if (r.shapeType == "rect") {
            r.x += d.x();
            r.y += d.y();
        } else if (r.shapeType == "polygon") {
            for (auto& v : r.points)
                v += d;
        } else {
            r.cx += d.x();
            r.cy += d.y();
        }
    }
    return r;
}
void RoiItem::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) {
    QPen pen(QColor("#37efab"), 2);
    pen.setCosmetic(true);
    p->setPen(pen);
    p->setBrush(QColor(40, 230, 170, 28));
    p->drawPath(spec.path());
    if (editable && isSelected()) {
        drawGuide(p);
        p->setBrush(QColor("#163e49"));
        for (auto pt : handles())
            p->drawEllipse(pt, 4 / zoom, 4 / zoom);
    }
}
