#include "core.h"
#include <QTransform>
#include <cmath>
static QVector<QPointF> vertices(Json r) {
    QVector<QPointF> pts;
    for (auto p : r.value("points").toArray()) {
        auto a = p.toArray();
        require(a.size() == 2 && a.at(0).isDouble() && a.at(1).isDouble(), trDemo("Invalid ROI"));
        pts << QPointF(a.at(0).toDouble(), a.at(1).toDouble());
    }
    return pts;
}
QPainterPath RoiSpec::path() const {
    QPainterPath path;

    QString s = shapeType;
    QPointF c(cx, cy);
    double w = width, h = height;
    if (s == "rect")
        path.addRect(x, y, w, h);
    if (s == "rotated") {
        path.addRect(-w / 2, -h / 2, w, h);
        QTransform t;
        t.translate(c.x(), c.y());
        t.rotate(angleDeg);
        path = t.map(path);
    }
    if (s == "circle")
        path.addEllipse(c, radius, radius);
    if (s == "ellipse")
        path.addEllipse(c, rx, ry);
    if (s == "polygon") {
        path.addPolygon(QPolygonF(points));
        path.closeSubpath();
    }
    return path;
}
RoiSpec RoiSpec::fromJson(const Json& r) {
    RoiSpec roi;
    if (r.isEmpty())
        return roi;
    QString err = trDemo("Invalid ROI");
    require(r.value("enabled").isBool(), err);
    if (!r.value("enabled").toBool() && r.size() == 1)
        return roi;
    QString s = r.value("shapeType").toString();
    static const QMap<QString, QString> keys = {{"rect", "x y width height"},
                                                {"rotated", "cx cy width height angleDeg"},
                                                {"circle", "cx cy radius"},
                                                {"ellipse", "cx cy rx ry"},
                                                {"polygon", "points"}};
    require(keys.contains(s) && (!r.contains("mask") || r.value("mask").isBool()), err);
    auto fields = keys[s].split(' ');
    require(r.size() == 2 + fields.size() + int(r.contains("mask")), err);

    roi.enabled = r.value("enabled").toBool();
    roi.shapeType = s;
    roi.mask = r.value("mask").toBool();
    if (s == "polygon")
        roi.points = vertices(r);
    else
        for (auto key : fields)
            require(r.value(key).isDouble(), err);
    roi.x = r.value("x").toDouble();
    roi.y = r.value("y").toDouble();
    roi.width = r.value("width").toDouble();
    roi.height = r.value("height").toDouble();
    roi.cx = r.value("cx").toDouble();
    roi.cy = r.value("cy").toDouble();
    roi.angleDeg = r.value("angleDeg").toDouble();
    roi.radius = r.value("radius").toDouble();
    roi.rx = r.value("rx").toDouble();
    roi.ry = r.value("ry").toDouble();

    roi.validate();
    return roi;
}
Json RoiSpec::toJson() const {
    if (shapeType.isEmpty())
        return {};
    Json r{{"enabled", enabled}, {"shapeType", shapeType}};
    if (mask)
        r["mask"] = true;
    if (shapeType == "polygon") {
        QJsonArray pts;
        for (auto p : points)
            pts.append(QJsonArray{p.x(), p.y()});
        r["points"] = pts;
    } else {
        if (shapeType == "rect") {
            r["x"] = x;
            r["y"] = y;
        } else {
            r["cx"] = cx;
            r["cy"] = cy;
        }
        if (shapeType == "circle")
            r["radius"] = radius;
        else if (shapeType == "ellipse") {
            r["rx"] = rx;
            r["ry"] = ry;
        } else {
            r["width"] = width;
            r["height"] = height;
            if (shapeType == "rotated")
                r["angleDeg"] = angleDeg;
        }
    }
    return r;
}
void RoiSpec::validate(QSize size) const {
    if (!enabled && shapeType.isEmpty() && !mask)
        return;
    auto err = trDemo("Invalid ROI");
    require(!shapeType.isEmpty() && (!mask || enabled), err);
    if (shapeType == "polygon") {
        require(points.size() >= 3, err);
        double area = 0;
        for (int i = 0; i < points.size(); ++i) {
            auto a = points[i], b = points[(i + 1) % points.size()];
            require(a != b && a.x() >= 0 && a.y() >= 0 && a.x() < 1e9 && a.y() < 1e9, err);
            area += a.x() * b.y() - a.y() * b.x();
        }
        require(std::abs(area) >= 1, err);
    } else if (shapeType == "circle")
        require(radius >= 1, err);
    else if (shapeType == "ellipse")
        require(rx >= 1 && ry >= 1, err);
    else
        require((shapeType == "rect" || shapeType == "rotated") && width >= 1 && height >= 1 &&
                    std::abs(angleDeg) < 1e9,
                err);
    QRectF b = path().boundingRect();
    require(!b.isEmpty() && b.left() >= 0 && b.top() >= 0 && b.right() < 1e9 && b.bottom() < 1e9, err);
    if (size.isValid())
        require(b.right() <= size.width() - 1 && b.bottom() <= size.height() - 1,
                trDemo("ROI outside image"));
}
