#include "view.h"
#include <opencv2/imgproc.hpp>
ImageView::ImageView(QWidget* parent) : QGraphicsView(parent) {
    setScene(new QGraphicsScene(this));
    image = scene()->addPixmap({});
    setBackgroundBrush(QColor("#192534"));
    setRenderHint(QPainter::Antialiasing);
    setMouseTracking(true);
    setTransformationAnchor(AnchorUnderMouse);
}
void ImageView::showFrame(ImageFrame f, const RoiSpec& r, bool editable) {
    mode.clear();
    polygon.clear();
    drag = false;
    editing = editable;
    panning = false;
    setRegion(f.empty() ? RoiSpec() : r);
    setCursor(Qt::ArrowCursor);
    QSize size(f.mat.cols, f.mat.rows);
    if (f.empty())
        image->setPixmap({});
    else {
        bool gray = f.format == PixelFormat::Gray;
        cv::Mat m = f.mat;
        if (!gray && f.format != PixelFormat::RGB)
            cv::cvtColor(f.mat, m, f.format == PixelFormat::HSV ? cv::COLOR_HSV2RGB : cv::COLOR_BGR2RGB);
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
void ImageView::fit() {
    if (!dims.isEmpty())
        fitInView(image, Qt::KeepAspectRatio);
    if (item)
        item->setZoom(transform().m11());
}
void ImageView::begin(QString s) {
    mode = s;
    polygon.clear();
    setCursor(Qt::CrossCursor);
    setFocus();
    viewport()->update();
}

void ImageView::setRegion(const RoiSpec& r) {
    delete item;
    item = RoiItem::create(r, editing, transform().m11(), image);
    viewport()->update();
}
bool ImageView::preview(const RoiSpec& r) {
    try {
        r.validate(dims);
    } catch (const QString& error) {
        emit status(error);
        return false;
    }
    if (!item || item->dataSpec().shapeType != r.shapeType)
        setRegion(r);
    else
        item->setSpec(r);
    return true;
}
void ImageView::drawForeground(QPainter* p, const QRectF&) {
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
    p->setBrush(Qt::NoBrush);
    p->drawPolyline(QPolygonF(polygon));
    for (auto pt : polygon)
        p->drawEllipse(pt, d, d);
    p->restore();
}
void ImageView::wheelEvent(QWheelEvent* e) {
    double factor = e->angleDelta().y() > 0 ? 1.2 : 1 / 1.2;
    zoomBy(factor);
}
void ImageView::zoomBy(double factor) {
    double z = transform().m11() * factor;
    if (z > .001 && z < 200)
        scale(factor, factor);
    if (item)
        item->setZoom(transform().m11());
}
void ImageView::mousePressEvent(QMouseEvent* e) {
    pan = e->pos();
    anchor = pixel(pan);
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
        original = item ? item->dataSpec() : RoiSpec();
        handle = -1;
        if (!mode.isEmpty()) {
            drag = true;
            return;
        }

        if (item && (handle = item->hit(anchor)) != -2) {
            drag = true;
            return;
        }
    }
    panning = true;
}
void ImageView::mouseMoveEvent(QMouseEvent* e) {
    auto p = pixel(e->pos());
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

    if (mode.isEmpty()) {
        if (item)
            preview(item->dragged(original, handle, anchor, p));
        return;
    }
    RoiSpec r;
    r.enabled = true;
    r.mask = original.mask;
    r.shapeType = mode;
    QRectF b = QRectF(anchor, p).normalized();
    if (mode == "circle" || mode == "ellipse") {
        r.cx = anchor.x();
        r.cy = anchor.y();
        if (mode == "circle")
            r.radius = QLineF(anchor, p).length();
        else {
            r.rx = b.width();
            r.ry = b.height();
        }
    } else {
        r.width = b.width();
        r.height = b.height();
        if (mode == "rect") {
            r.x = b.left();
            r.y = b.top();
        } else {
            r.cx = b.center().x();
            r.cy = b.center().y();
        }
    }
    preview(r);
}
void ImageView::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::MiddleButton) {
        panning = false;
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    panning = false;
    if (!drag)
        return;
    drag = false;
    mode.clear();
    setCursor(Qt::ArrowCursor);
    if (item && item->dataSpec().toJson() != original.toJson()) {
        auto committed = item->dataSpec();
        emit edited(committed);
    }
}
void ImageView::mouseDoubleClickEvent(QMouseEvent* e) {
    if (mode != "polygon")
        return;
    auto pt = pixel(e->pos());
    if (polygon.isEmpty() || polygon.last() != pt)
        polygon << pt;
    if (polygon.size() > 3 && polygon.first() == polygon.last())
        polygon.removeLast();

    RoiSpec r;
    r.enabled = true;
    r.shapeType = "polygon";
    r.points = polygon;
    r.mask = item && item->dataSpec().mask;
    if (preview(r)) {
        polygon.clear();
        mode.clear();
        setCursor(Qt::ArrowCursor);
        emit edited(r);
    } else {
        if (!image->contains(pt))
            polygon.removeLast();
        emit rejected(trDemo("Invalid ROI"));
    }
}
void ImageView::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) {
        if (drag) {
            setRegion(original);
        }
        drag = false;
        polygon.clear();
        mode.clear();
        setCursor(Qt::ArrowCursor);
        viewport()->update();
    } else
        QGraphicsView::keyPressEvent(e);
}
