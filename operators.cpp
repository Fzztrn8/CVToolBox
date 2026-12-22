#include "core.h"
#include <opencv2/imgproc.hpp>

namespace {
class OperatorBase : public IOperator {
  protected:
    const OperatorDescriptor& descriptor;
    virtual ImageFrame process(const ImageFrame&, const QVariantMap&) const = 0;
    static cv::Size kernel(const QVariantMap& p) {
        int n = p.value("ksize").toInt();
        return {n, n};
    }
    static ImageFrame grayResult(const cv::Mat& m) { return {m, PixelFormat::Gray}; }

  public:
    explicit OperatorBase(const OperatorDescriptor& d) : descriptor(d) {}
    bool supportsRoi() const final { return descriptor.mask; }
    bool validate(const QVariantMap& params, QString& error) const final {
        error.clear();
        try {
            descriptor.params(params);
            return true;
        } catch (const QString& e) {
            error = e;
            return false;
        }
    }
    bool execute(const ImageFrame& input, ImageFrame& output, const QVariantMap& params,
                 QString& error) final {
        error.clear();
        try {
            auto p = descriptor.params(params);
            if (descriptor.id != "Read") {
                require(!input.empty(), trDemo("Missing input"));
                require(input.mat.dims == 2 &&
                            input.mat.type() == (input.format == PixelFormat::Gray ? CV_8UC1 : CV_8UC3),
                        trDemo("Invalid pixel format"));
            }
            auto result = process(input, p);
            require(!result.empty(), trDemo("Invalid pixel format"));
            output = result;
            return true;
        } catch (const QString& e) {
            error = e;
        } catch (const cv::Exception& e) {
            error = QString::fromUtf8(e.what());
        } catch (const std::exception& e) {
            error = QString::fromUtf8(e.what());
        } catch (...) {
            error = trDemo("Unknown error");
        }
        output = ImageFrame();
        return false;
    }
};
class ReadOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame&, const QVariantMap& p) const override {
        return readImage(p.value("path").toString(), p.value("mode").toString());
    }
};
class SaveOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        saveImage(p.value("path").toString(), in);
        return in;
    }
};
class GrayscaleOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap&) const override {
        if (in.format == PixelFormat::Gray)
            return in;
        cv::Mat m;
        if (in.format == PixelFormat::RGB)
            cv::cvtColor(in.mat, m, cv::COLOR_RGB2GRAY);
        else
            cv::cvtColor(asBgr(in), m, cv::COLOR_BGR2GRAY);
        return grayResult(m);
    }
};
class ColorOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        require(in.format != PixelFormat::Gray, trDemo("Color input required"));
        auto target = p.value("target").toString();
        if (target == "BGR")
            return {asBgr(in), PixelFormat::BGR};
        require(in.format == PixelFormat::BGR, trDemo("Convert to BGR first"));
        cv::Mat m;
        cv::cvtColor(in.mat, m, target == "RGB" ? cv::COLOR_BGR2RGB : cv::COLOR_BGR2HSV);
        return {m, target == "RGB" ? PixelFormat::RGB : PixelFormat::HSV};
    }
};
class MorphologyOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        static const QMap<QString, int> shapes = {
            {"Rectangle", cv::MORPH_RECT}, {"Cross", cv::MORPH_CROSS}, {"Ellipse", cv::MORPH_ELLIPSE}};
        static const QMap<QString, int> ops = {{"Erode", cv::MORPH_ERODE},
                                               {"Dilate", cv::MORPH_DILATE},
                                               {"Open", cv::MORPH_OPEN},
                                               {"Close", cv::MORPH_CLOSE},
                                               {"Gradient", cv::MORPH_GRADIENT}};
        auto elem = cv::getStructuringElement(shapes.value(p.value("shape").toString()), kernel(p));
        cv::Mat m;
        cv::morphologyEx(in.mat, m, ops.value(p.value("operation").toString()), elem, {-1, -1},
                         p.value("iterations").toInt());
        return {m, in.format};
    }
};
class LinearOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        cv::Mat m;
        in.mat.convertTo(m, -1, p.value("alpha").toDouble(), p.value("beta").toDouble());
        return {m, in.format};
    }
};
class MeanOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        cv::Mat m;
        cv::blur(in.mat, m, kernel(p));
        return {m, in.format};
    }
};
class GaussianOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        cv::Mat m;
        cv::GaussianBlur(in.mat, m, kernel(p), p.value("sigmaX").toDouble(),
                         p.value("sigmaY").toDouble());
        return {m, in.format};
    }
};
class MedianOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        cv::Mat m;
        cv::medianBlur(in.mat, m, p.value("ksize").toInt());
        return {m, in.format};
    }
};
class EqualizeOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap&) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::equalizeHist(in.mat, m);
        return {m, in.format};
    }
};
class ThresholdOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::threshold(in.mat, m, p.value("threshold").toInt(), p.value("maxValue").toInt(),
                      cv::THRESH_BINARY);
        return {m, in.format};
    }
};
class OtsuOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::threshold(in.mat, m, 0, p.value("maxValue").toInt(), cv::THRESH_OTSU);
        return {m, in.format};
    }
};
class SobelOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::Mat signedMat;
        bool x = p.value("axis").toString() == "X";
        cv::Sobel(in.mat, signedMat, CV_16S, x, !x);
        cv::convertScaleAbs(signedMat, m);
        return {m, in.format};
    }
};
class LaplacianOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap&) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::Mat signedMat;
        cv::Laplacian(in.mat, signedMat, CV_16S);
        cv::convertScaleAbs(signedMat, m);
        return {m, in.format};
    }
};
class CannyOperator final : public OperatorBase {
  public:
    using OperatorBase::OperatorBase;
    ImageFrame process(const ImageFrame& in, const QVariantMap& p) const override {
        require(in.format == PixelFormat::Gray, trDemo("Convert to grayscale first"));
        cv::Mat m;
        cv::Canny(in.mat, m, p.value("low").toInt(), p.value("high").toInt());
        return {m, in.format};
    }
};
template <class T> IOperator* construct(const OperatorDescriptor& d) {
    return new T(d);
}
} // namespace
std::unique_ptr<IOperator> OperatorRegistry::create(const QString& typeId) {
    using Creator = IOperator* (*)(const OperatorDescriptor&);
    static const QHash<QString, Creator> factories = {
        {"read", &construct<ReadOperator>},
        {"save", &construct<SaveOperator>},
        {"grayscale", &construct<GrayscaleOperator>},
        {"color", &construct<ColorOperator>},
        {"morphology", &construct<MorphologyOperator>},
        {"linear", &construct<LinearOperator>},
        {"mean", &construct<MeanOperator>},
        {"gaussian", &construct<GaussianOperator>},
        {"median", &construct<MedianOperator>},
        {"equalize", &construct<EqualizeOperator>},
        {"threshold", &construct<ThresholdOperator>},
        {"otsu", &construct<OtsuOperator>},
        {"sobel", &construct<SobelOperator>},
        {"laplacian", &construct<LaplacianOperator>},
        {"canny", &construct<CannyOperator>},
    };
    auto factory = factories.value(typeId, nullptr);
    require(factory != nullptr, trDemo("Unknown operator") + " " + typeId);
    return std::unique_ptr<IOperator>(factory(descriptor(typeId)));
}
int getApiVersion() {
    return ApiVersion;
}
IOperator* createOperator(const char* id) {
    try {
        return OperatorRegistry::create(QString::fromUtf8(id)).release();
    } catch (...) {
        return nullptr;
    }
}
void destroyOperator(IOperator* op) {
    delete op;
}
