#include "core.h"
#include <cmath>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
const QVector<OperatorDescriptor>& OperatorRegistry::descriptors() {
    static const Param path = {"path", ""}, k = {"ksize", 3, 1, 99},
                       sigma = {"sigmaX", 1., 0, 100, true};
    static const QVector<OperatorDescriptor> items = {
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
const OperatorDescriptor& OperatorRegistry::descriptor(const QString& id) {
    for (auto& t : OperatorRegistry::descriptors())
        if (t.id.toLower() == id)
            return t;
    throw trDemo("Unknown operator") + " " + id;
}
QVariantMap OperatorDescriptor::params(const QVariantMap& overrides) const {
    for (auto it = overrides.begin(); it != overrides.end(); ++it) {
        auto type = it.value().type();
        require(type == QVariant::String || type == QVariant::Int || type == QVariant::Double ||
                    type == QVariant::LongLong || type == QVariant::UInt,
                trDemo("Invalid parameter") + " " + it.key());
    }
    auto p = Json::fromVariantMap(overrides);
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
    return result.toVariantMap();
}
static void writeFile(QString path, const QByteArray& bytes) {
    QSaveFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit(),
            trDemo("Cannot save") + " " + path);
}
ImageFrame readImage(QString path, QString mode) {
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
    return {m, m.channels() == 1 ? PixelFormat::Gray : PixelFormat::BGR};
}
cv::Mat asBgr(ImageFrame f) {
    cv::Mat m;
    if (f.format == PixelFormat::HSV || f.format == PixelFormat::RGB)
        cv::cvtColor(f.mat, m, f.format == PixelFormat::RGB ? cv::COLOR_RGB2BGR : cv::COLOR_HSV2BGR);
    else
        m = f.mat;
    return m;
}
void saveImage(QString path, ImageFrame frame) {
    std::vector<uchar> bytes;
    auto ext = QFileInfo(path).suffix().toLower();
    require(QStringList{"png", "jpg", "jpeg", "bmp", "tif", "tiff"}.contains(ext) &&
                cv::imencode(("." + ext).toStdString(), asBgr(frame), bytes),
            trDemo("Invalid output format"));
    writeFile(path, QByteArray::fromRawData((const char*)bytes.data(), int(bytes.size())));
}

void TaskSpec::validate() {
    const auto& spec = OperatorRegistry::descriptor(typeId);
    params = spec.params(params);
    roi.validate();
    require(!roi.mask || spec.mask, trDemo("Mask unavailable"));
    require(!(typeId == "read" && roi.enabled), trDemo("Missing input"));
}
