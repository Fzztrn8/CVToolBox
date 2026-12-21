#include "core.h"
#include <cmath>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
const QVector<Tool>& registry() {
    static const Param path = {"path", ""}, k = {"ksize", 3, 1, 99},
                       sigma = {"sigmaX", 1., 0, 100, true};
    static const QVector<Tool> items = {
        {"Read", "Files", {path, {"mode", "BGR", 0, 0, false, {"BGR", "Gray", "Auto"}}}, false},
        {"Save", "Files", {path}, false},
        {"Grayscale", "Intensity", {}, false},
        {"Linear", "Intensity", {{"alpha", 1, -100, 100, true}, {"beta", 0, -255, 255, true}}},
        {"Equalize", "Intensity", {}},
        {"Threshold", "Binary", {{"threshold", 127, 0, 255}, {"maxValue", 255, 0, 255}}},
        {"Otsu", "Binary", {{"maxValue", 255, 0, 255}}},
        {"Morphology",
         "Morphology",
         {{"operation", "Erode", 0, 0, false, {"Erode", "Dilate", "Open", "Close", "Gradient"}},
          {"shape", "Rectangle", 0, 0, false, {"Rectangle", "Cross", "Ellipse"}},
          k,
          {"iterations", 1, 1, 100}}},
        {"Mean", "Filters", {k}},
        {"Gaussian", "Filters", {{"ksize", 5, 0, 99}, sigma, {"sigmaY", 0, 0, 100, true}}},
        {"Median", "Filters", {{"ksize", 3, 3, 99}}},
        {"Sobel", "Edges", {{"axis", "X", 0, 0, false, {"X", "Y"}}}},
        {"Laplacian", "Edges", {}},
        {"Canny", "Edges", {{"low", 50, 0, 10000}, {"high", 150, 0, 10000}}},
        {"Color", "Color", {{"target", "RGB", 0, 0, false, {"RGB", "BGR", "HSV"}}}, false}};
    return items;
}
const Tool& tool(QString id) {
    for (auto& t : registry())
        if (t.id.toLower() == id)
            return t;
    throw trDemo("Unknown operator") + " " + id;
}
Json Tool::params(Json p) const {
    Json result;
    for (auto f : fields) {
        auto v = p.contains(f.key) ? p.value(f.key) : f.initial;
        double n = v.toDouble();
        require(f.initial.isString()
                    ? v.isString() && (f.choices.isEmpty() || f.choices.contains(v.toString()))
                    : v.isDouble() && n >= f.min && n <= f.max && (f.decimal || std::floor(n) == n),
                trDemo("Invalid parameter") + " " + trDemo(f.key));
        result[f.key] = v;
        p.remove(f.key);
    }
    require(p.isEmpty(), trDemo("Unknown parameter"));
    int k = result.value("ksize").toInt();
    if (id == "Gaussian" || id == "Median" || id == "Morphology")
        require(k % 2 || (k == 0 && result.value("sigmaX").toDouble() > 0),
                trDemo("Use an odd kernel or automatic Gaussian with positive sigma"));
    if (id == "Canny")
        require(result.value("low").toInt() < result.value("high").toInt(),
                trDemo("Low must be below high"));
    return result;
}
QVector<QPointF> vertices(Json r) {
    QVector<QPointF> pts;
    for (auto p : r.value("points").toArray()) {
        auto a = p.toArray();
        require(a.size() == 2 && a.at(0).isDouble() && a.at(1).isDouble(), trDemo("Invalid ROI"));
        pts << QPointF(a.at(0).toDouble(), a.at(1).toDouble());
    }
    return pts;
}
QPainterPath geometry(Json r) {
    QPainterPath path;
    auto n = [&](QString k) { return r.value(k).toDouble(); };
    QString s = r.value("shapeType").toString();
    QPointF c(n("cx"), n("cy"));
    double w = n("width"), h = n("height");
    if (s == "rect")
        path.addRect(n("x"), n("y"), w, h);
    if (s == "rotated") {
        path.addRect(-w / 2, -h / 2, w, h);
        QTransform t;
        t.translate(c.x(), c.y());
        t.rotate(n("angleDeg"));
        path = t.map(path);
    }
    if (s == "circle")
        path.addEllipse(c, n("radius"), n("radius"));
    if (s == "ellipse")
        path.addEllipse(c, n("rx"), n("ry"));
    if (s == "polygon") {
        path.addPolygon(QPolygonF(vertices(r)));
        path.closeSubpath();
    }
    return path;
}
void checkRoi(Json r, QSize size) {
    if (r.isEmpty())
        return;
    QString err = trDemo("Invalid ROI");
    require(r.value("enabled").isBool(), err);
    if (!r.value("enabled").toBool() && r.size() == 1)
        return;
    QString s = r.value("shapeType").toString();
    static const QMap<QString, QString> keys = {{"rect", "x y width height"},
                                                {"rotated", "cx cy width height angleDeg"},
                                                {"circle", "cx cy radius"},
                                                {"ellipse", "cx cy rx ry"},
                                                {"polygon", "points"}};
    require(keys.contains(s) && (!r.contains("mask") || r.value("mask").isBool()), err);
    auto fields = keys[s].split(' ');
    require(r.size() == 2 + fields.size() + int(r.contains("mask")), err);
    if (s == "polygon") {
        auto pts = vertices(r);
        require(pts.size() >= 3, err);
        double area = 0;
        for (int i = 0; i < pts.size(); ++i) {
            auto a = pts[i], b = pts[(i + 1) % pts.size()];
            require(a != b, err);
            area += a.x() * b.y() - a.y() * b.x();
        }
        require(std::abs(area) >= 1, err);
    } else
        for (auto key : fields) {
            auto v = r.value(key);
            require(v.isDouble() && std::abs(v.toDouble()) < 1e9, err);
            if (QStringList{"width", "height", "radius", "rx", "ry"}.contains(key))
                require(v.toDouble() >= 1, err);
        }
    QRectF b = geometry(r).boundingRect();
    require(b.left() >= 0 && b.top() >= 0 && b.right() < 1e9 && b.bottom() < 1e9, err);
    if (size.isValid())
        require(b.right() <= size.width() - 1 && b.bottom() <= size.height() - 1,
                trDemo("ROI outside image"));
}
Json defaultBox() {
    QJsonArray a;
    for (auto t : registry())
        a.append(Json{{"typeId", t.id.toLower()},
                      {"category", t.category},
                      {"enabled", true},
                      {"defaultParams", t.params()}});
    return {{"schemaVersion", 1}, {"tools", a}};
}
Json workflow(const QVector<Task>& tasks, QString source) {
    QJsonArray a;
    for (auto t : tasks)
        a.append(Json{{"id", t.id.toString()},
                      {"typeId", t.type},
                      {"params", t.params},
                      {"roi", t.roi},
                      {"enabled", t.enabled}});
    return {{"schemaVersion", 1}, {"sourcePath", source}, {"tasks", a}};
}
Task decodeTask(Json o) {
    return {QUuid(o.value("id").toString()), o.value("typeId").toString(), o.value("params").toObject(),
            o.value("roi").toObject(), o.value("enabled").toBool()};
}
Json loadConfig(QString path, bool box) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), trDemo("Cannot open file") + " " + path);
    auto root = QJsonDocument::fromJson(f.readAll()).object();
    QString key = box ? "tools" : "tasks", param = box ? "defaultParams" : "params",
            err = trDemo("Invalid configuration");
    require(root.value("schemaVersion") == QJsonValue(1) && root.value(key).isArray(), err);
    auto resolve = [&](QString p) {
        return p.isEmpty() ? p : QFileInfo(path).dir().absoluteFilePath(p);
    };
    if (!box && root.contains("sourcePath")) {
        require(root.value("sourcePath").isString(), err);
        root["sourcePath"] = resolve(root.value("sourcePath").toString());
    }
    require(root.size() == 2 + int(!box && root.contains("sourcePath")), err);
    QSet<QUuid> ids;
    QJsonArray out;
    for (auto v : root.value(key).toArray()) {
        Json o = v.toObject();
        auto t = tool(o.value("typeId").toString());
        require(o.value("enabled").isBool() && (!o.contains(param) || o.value(param).isObject()), err);
        Json p = t.params(o.value(param).toObject());
        if (p.contains("path"))
            p["path"] = resolve(p.value("path").toString());
        o[param] = p;
        if (box)
            require(o.size() == 4 && !o.value("category").toString().trimmed().isEmpty(), err);
        else {
            auto task = decodeTask(o);
            require(!task.id.isNull() && !ids.contains(task.id) &&
                        (!o.contains("roi") || o.value("roi").isObject()) &&
                        o.size() == 4 + int(o.contains("roi")),
                    err);
            ids.insert(task.id);
            checkRoi(task.roi);
            require(t.mask || !task.roi.value("mask").toBool(), trDemo("Mask unavailable"));
        }
        out.append(o);
    }
    root[key] = out;
    return root;
}
static void writeFile(QString path, const QByteArray& bytes) {
    QSaveFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit(),
            trDemo("Cannot save") + " " + path);
}
void saveConfig(QString path, Json data) {
    writeFile(path, QJsonDocument(data).toJson());
}
Frame readImage(QString path, QString mode) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), trDemo("Cannot open file") + " " + path);
    QByteArray bytes = f.readAll();
    require(!bytes.isEmpty(), trDemo("Empty file"));
    cv::Mat m = cv::imdecode(cv::Mat(1, bytes.size(), CV_8U, bytes.data()), cv::IMREAD_UNCHANGED);
    require(!m.empty() && (m.type() == CV_8UC1 || m.type() == CV_8UC3),
            trDemo("Expected 8-bit gray or color image"));
    if (mode == "Gray" && m.channels() == 3)
        cv::cvtColor(m, m, cv::COLOR_BGR2GRAY);
    if (mode == "BGR" && m.channels() == 1)
        cv::cvtColor(m, m, cv::COLOR_GRAY2BGR);
    return {m, m.channels() == 1 ? Format::Gray : Format::BGR};
}
cv::Mat asBgr(Frame f) {
    cv::Mat m;
    if (f.format == Format::HSV || f.format == Format::RGB)
        cv::cvtColor(f.mat, m, f.format == Format::RGB ? cv::COLOR_RGB2BGR : cv::COLOR_HSV2BGR);
    else
        m = f.mat;
    return m;
}
void saveImage(QString path, Frame frame) {
    std::vector<uchar> bytes;
    auto ext = QFileInfo(path).suffix().toLower();
    require(QStringList{"png", "jpg", "jpeg", "bmp", "tif", "tiff"}.contains(ext) &&
                cv::imencode(("." + ext).toStdString(), asBgr(frame), bytes),
            trDemo("Invalid output format"));
    writeFile(path, QByteArray::fromRawData((const char*)bytes.data(), int(bytes.size())));
}
