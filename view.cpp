#include "view.h"
#include <opencv2/imgproc.hpp>
static Json withPoints(Json r, QVector<QPointF> pts) {
    QJsonArray a;
    for (auto p : pts)
        a.append(QJsonArray{p.x(), p.y()});
    r["points"] = a;
    return r;
}
View::View() {
    setScene(new QGraphicsScene(this));
    image = scene()->addPixmap({});
    setBackgroundBrush(QColor("#192534"));
    setRenderHint(QPainter::Antialiasing);
    setMouseTracking(true);
    setTransformationAnchor(AnchorUnderMouse);
}
void View::showFrame(Frame f, Json r, bool editable) {
    mode.clear();
    polygon.clear();
    drag = false;
    editing = editable;
    roi = r;
    setCursor(Qt::ArrowCursor);
    QSize size(f.mat.cols, f.mat.rows);
    if (f.empty())
        image->setPixmap({});
    else {
        bool gray = f.format == Format::Gray;
        cv::Mat m = f.mat;
        if (!gray && f.format != Format::RGB)
            cv::cvtColor(f.mat, m, f.format == Format::HSV ? cv::COLOR_HSV2RGB : cv::COLOR_BGR2RGB);
        image->setPixmap(
            QPixmap::fromImage(QImage(m.data, m.cols, m.rows, int(m.step),
                                      gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888)
                                   .copy()));
    }
    setSceneRect(image->boundingRect());
    if (size != dims) {
        dims = size;
        fit();
    }
    viewport()->update();
}
void View::fit() {
    if (!dims.isEmpty())
        fitInView(image, Qt::KeepAspectRatio);
}
void View::begin(QString s) {
    mode = s;
    polygon.clear();
    setCursor(Qt::CrossCursor);
    setFocus();
    viewport()->update();
}
static QPointF rotatePoint(QPointF p, double deg) {
    return QTransform().rotate(deg).map(p);
}
QVector<QPointF> View::handles() const {
    QVector<QPointF> pts;
    if (!roi.value("enabled").toBool())
        return pts;
    auto s = roi.value("shapeType").toString();
    QRectF b = ::geometry(roi).boundingRect();
    auto c = b.center();
    double z = transform().m11();
    if (s == "polygon") {
        pts = vertices(roi);
        pts << b.bottomRight() + QPointF(14, 14) / z;
    } else if (s == "ellipse" || s == "circle")
        pts << QPointF(b.right(), c.y()) << QPointF(c.x(), b.top());
    else {
        double w = roi.value("width").toDouble() / 2, h = roi.value("height").toDouble() / 2;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
                if (x || y)
                    pts << c + rotatePoint({x * w, y * h}, roi.value("angleDeg").toDouble());
        if (s == "rotated")
            pts << c + rotatePoint({0, -h - 22 / z}, roi.value("angleDeg").toDouble());
    }
    return pts;
}
void View::drawForeground(QPainter* p, const QRectF&) {
    p->save();
    double d = 4 / transform().m11();
    QPen pen(QColor("#37efab"), 2);
    pen.setCosmetic(true);
    p->setPen(pen);
    if (dims.isEmpty()) {
        p->resetTransform();
        p->setPen(QColor("#c0ccdb"));
        p->drawText(viewport()->rect(), Qt::AlignCenter, trDemo("Open an image or add a Read task"));
        p->restore();
        return;
    }
    if (roi.value("enabled").toBool()) {
        p->setBrush(QColor(40, 230, 170, 28));
        p->drawPath(::geometry(roi));
        if (editing) {
            auto pts = handles();
            if (roi.value("shapeType") == "rotated")
                p->drawLine(pts[1], pts.last());
            p->setBrush(QColor("#163e49"));
            for (auto pt : pts)
                p->drawEllipse(pt, d, d);
        }
    }
    p->setBrush(Qt::NoBrush);
    p->drawPolyline(QPolygonF(polygon));
    for (auto pt : polygon)
        p->drawEllipse(pt, d, d);
    p->restore();
}
void View::wheelEvent(QWheelEvent* e) {
    double factor = e->angleDelta().y() > 0 ? 1.2 : 1 / 1.2;
    double z = transform().m11() * factor;
    if (z > .001 && z < 200)
        scale(factor, factor);
}
void View::mousePressEvent(QMouseEvent* e) {
    pan = e->pos();
    anchor = mapToScene(pan);
    if (e->button() == Qt::MiddleButton) {
        panning = true;
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    if (editing) {
        if (mode == "polygon") {
            if (image->contains(anchor) && (polygon.isEmpty() || polygon.last() != anchor))
                polygon << anchor;
            viewport()->update();
            return;
        }
        original = roi;
        handle = -1;
        if (!mode.isEmpty()) {
            drag = true;
            return;
        }
        auto pts = handles();
        for (int i = 0; i < pts.size(); ++i)
            if (QLineF(anchor, pts[i]).length() * transform().m11() < 8) {
                handle = i;
                drag = true;
                return;
            }
        if (roi.value("enabled").toBool() && ::geometry(roi).contains(anchor)) {
            drag = true;
            return;
        }
    }
    panning = true;
}
void View::preview(Json r) {
    try {
        checkRoi(r, dims);
        roi = r;
        viewport()->update();
    } catch (QString s) {
        emit status(s);
    }
}
void View::mouseMoveEvent(QMouseEvent* e) {
    auto p = mapToScene(e->pos());
    if (panning) {
        auto delta = e->pos() - pan;
        pan = e->pos();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
        return;
    }
    if (image->contains(p))
        emit status(QString("X %1   Y %2    %3%   |   %4 × %5")
                        .arg(int(p.x()))
                        .arg(int(p.y()))
                        .arg(transform().m11() * 100, 0, 'f', 1)
                        .arg(dims.width())
                        .arg(dims.height()));
    if (!drag)
        return;
    auto delta = p - anchor;
    Json r = original;
    QString s = r.value("shapeType").toString();
    auto b = ::geometry(r).boundingRect();
    auto c = b.center();
    if (!mode.isEmpty()) {
        r = {{"enabled", true}, {"shapeType", mode}, {"mask", original.value("mask").toBool()}};
        b = QRectF(anchor, p).normalized();
        if (mode == "rect") {
            r["x"] = b.left();
            r["y"] = b.top();
        } else {
            r["cx"] = anchor.x();
            r["cy"] = anchor.y();
        }
        if (mode == "circle")
            r["radius"] = QLineF(anchor, p).length();
        else if (mode == "ellipse") {
            r["rx"] = b.width();
            r["ry"] = b.height();
        } else {
            if (mode == "rotated") {
                r["angleDeg"] = 0;
                r["cx"] = b.center().x();
                r["cy"] = b.center().y();
            }
            r["width"] = b.width();
            r["height"] = b.height();
        }
    } else if (s == "polygon") {
        auto pts = vertices(r);
        if (handle < 0)
            for (auto& v : pts)
                v += delta;
        else if (handle == pts.size()) {
            double factor = QLineF(c, p).length() / qMax(.01, QLineF(c, anchor).length());
            for (auto& v : pts)
                v = c + (v - c) * factor;
        } else
            pts[handle] = p;
        r = withPoints(r, pts);
    } else if (handle < 0) {
        if (s == "rect") {
            r["x"] = b.left() + delta.x();
            r["y"] = b.top() + delta.y();
        } else {
            r["cx"] = c.x() + delta.x();
            r["cy"] = c.y() + delta.y();
        }
    } else if (s == "circle")
        r["radius"] = QLineF(c, p).length();
    else if (s == "ellipse") {
        if (handle == 0)
            r["rx"] = qAbs(p.x() - c.x());
        else
            r["ry"] = qAbs(p.y() - c.y());
    } else if (handle == 8)
        r["angleDeg"] = 90 - QLineF(c, p).angle();
    else {
        auto local = rotatePoint(p - c, -r.value("angleDeg").toDouble());
        if (handle != 1 && handle != 6)
            r["width"] = 2 * qAbs(local.x());
        if (handle != 3 && handle != 4)
            r["height"] = 2 * qAbs(local.y());
        if (s == "rect") {
            r["x"] = c.x() - r.value("width").toDouble() / 2;
            r["y"] = c.y() - r.value("height").toDouble() / 2;
        }
    }
    preview(r);
}
void View::mouseReleaseEvent(QMouseEvent*) {
    panning = false;
    if (!drag)
        return;
    drag = false;
    mode.clear();
    setCursor(Qt::ArrowCursor);
    if (roi != original)
        emit edited(roi);
}
void View::mouseDoubleClickEvent(QMouseEvent* e) {
    if (mode != "polygon")
        return;
    auto pt = mapToScene(e->pos());
    if (polygon.isEmpty() || polygon.last() != pt)
        polygon << pt;
    if (polygon.size() > 3 && polygon.first() == polygon.last())
        polygon.removeLast();
    auto r = withPoints(
        {{"shapeType", "polygon"}, {"enabled", true}, {"mask", roi.value("mask").toBool()}}, polygon);
    preview(r);
    if (roi == r) {
        polygon.clear();
        mode.clear();
        setCursor(Qt::ArrowCursor);
        emit edited(r);
    }
}
void View::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) {
        if (drag) {
            roi = original;
        }
        drag = false;
        polygon.clear();
        mode.clear();
        setCursor(Qt::ArrowCursor);
        viewport()->update();
    } else
        QGraphicsView::keyPressEvent(e);
}
