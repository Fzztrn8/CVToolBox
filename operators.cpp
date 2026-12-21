#include "core.h"
#include <opencv2/imgproc.hpp>

static cv::Mat makeMask(const Json& r, cv::Size size) {
    cv::Mat mask = cv::Mat::zeros(size, CV_8U);
    auto n = [&](QString key) { return cvRound(r.value(key).toDouble()); };
    auto s = r.value("shapeType").toString();
    cv::Point c(n("cx"), n("cy"));
    if (s == "circle")
        cv::circle(mask, c, n("radius"), 255, -1);
    else if (s == "ellipse")
        cv::ellipse(mask, c, {n("rx"), n("ry")}, 0, 0, 360, 255, -1);
    else {
        std::vector<cv::Point> points;
        for (auto p : geometry(r).toFillPolygon())
            points.emplace_back(qRound(p.x()), qRound(p.y()));
        cv::fillPoly(mask, std::vector<std::vector<cv::Point>>{points}, 255);
    }
    return mask;
}
class Operator final : public IOperator {
    QString id;

  public:
    explicit Operator(QString type) : id(type) {}
    Frame execute(const Frame& in, const Json& params, const Json& roi) override {
        auto spec = tool(id);
        Json p = spec.params(params);
        auto str = [&](QString k) { return p.value(k).toString(); };
        auto num = [&](QString k) { return p.value(k).toDouble(); };
        bool use = roi.value("enabled").toBool() && roi.value("mask").toBool();
        require(!use || spec.mask, trDemo("Mask unavailable"));
        if (id == "read")
            return readImage(str("path"), str("mode"));
        require(!in.empty(), trDemo("Missing input"));
        auto& src = in.mat;
        require(src.type() == (in.format == Format::Gray ? CV_8UC1 : CV_8UC3),
                trDemo("Invalid pixel format"));
        if (roi.value("enabled").toBool())
            checkRoi(roi, {src.cols, src.rows});
        if (id == "save") {
            saveImage(str("path"), in);
            return in;
        }
        Frame out;
        out.format = in.format;
        auto& dst = out.mat;
        int k = int(num("ksize"));
        cv::Size size(k, k);
        if (id == "grayscale") {
            if (in.format == Format::Gray)
                return in;
            cv::cvtColor(asBgr(in), dst, cv::COLOR_BGR2GRAY);
            out.format = Format::Gray;
        } else if (id == "color") {
            require(in.format != Format::Gray, trDemo("Color input required"));
            auto target = str("target");
            if (target == "BGR") {
                dst = asBgr(in);
                out.format = Format::BGR;
            } else {
                require(in.format == Format::BGR, trDemo("Convert to BGR first"));
                cv::cvtColor(src, dst, target == "RGB" ? cv::COLOR_BGR2RGB : cv::COLOR_BGR2HSV);
                out.format = target == "RGB" ? Format::RGB : Format::HSV;
            }
        } else if (id == "linear")
            src.convertTo(dst, -1, num("alpha"), num("beta"));
        else if (id == "mean")
            cv::blur(src, dst, size);
        else if (id == "gaussian")
            cv::GaussianBlur(src, dst, size, num("sigmaX"), num("sigmaY"));
        else if (id == "median")
            cv::medianBlur(src, dst, k);
        else if (id == "morphology") {
            auto shape = spec.fields[1].choices.indexOf(str("shape"));
            auto op = spec.fields[0].choices.indexOf(str("operation"));
            cv::morphologyEx(src, dst, op, cv::getStructuringElement(shape, size), {-1, -1},
                             int(num("iterations")));
        } else {
            require(in.format == Format::Gray, trDemo("Convert to grayscale first"));
            if (id == "equalize")
                cv::equalizeHist(src, dst);
            else if (id == "threshold" || id == "otsu")
                cv::threshold(src, dst, num("threshold"), num("maxValue"),
                              id == "otsu" ? cv::THRESH_OTSU : cv::THRESH_BINARY);
            else if (id == "canny")
                cv::Canny(src, dst, num("low"), num("high"));
            else {
                cv::Mat signedResult;
                if (id == "sobel")
                    cv::Sobel(src, signedResult, CV_16S, str("axis") == "X", str("axis") == "Y");
                else
                    cv::Laplacian(src, signedResult, CV_16S);
                cv::convertScaleAbs(signedResult, dst);
            }
        }
        if (use) {
            auto merged = src.clone();
            dst.copyTo(merged, makeMask(roi, src.size()));
            dst = merged;
        }
        return out;
    }
};
int getApiVersion() {
    return ApiVersion;
}
IOperator* createOperator(const char* id) {
    try {
        tool(id);
        return new Operator(id);
    } catch (...) {
        return nullptr;
    }
}
void destroyOperator(IOperator* op) {
    delete op;
}
