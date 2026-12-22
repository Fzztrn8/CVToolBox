#pragma once
#include <QPainterPath>
#include <QtCore>
#include <limits>
#include <memory>
#include <opencv2/core.hpp>

using Json = QJsonObject;
inline QString trDemo(const QString& s) {
    return QCoreApplication::translate("Demo", s.toUtf8().constData());
}
inline void require(bool ok, QString error) {
    if (!ok)
        throw error;
}
enum class PixelFormat { Gray, BGR, RGB, HSV };
struct ImageFrame {
    ImageFrame() = default;
    ImageFrame(cv::Mat data, PixelFormat fmt) : mat(data), format(fmt) {}
    cv::Mat mat;
    PixelFormat format = PixelFormat::BGR;
    bool empty() const { return mat.empty(); }
};
struct Param {
    Param(QString name, QJsonValue value, double lo = 0, double hi = 0, bool real = false,
          QStringList options = {})
        : key(name), initial(value), min(lo), max(hi), decimal(real), choices(options) {}
    QString key;
    QJsonValue initial;
    double min = 0, max = 0;
    bool decimal = false;
    QStringList choices = {};
};
struct OperatorDescriptor {
    OperatorDescriptor(QString name, QString group, QList<Param> params, bool supportsMask = true)
        : id(name), category(group), fields(params), mask(supportsMask) {}
    QString id, category;
    QList<Param> fields;
    bool mask = true;
    QVariantMap params(const QVariantMap& overrides = {}) const;
};

struct RoiSpec {
    bool enabled = false;
    QString shapeType;
    double x = 0, y = 0, width = 0, height = 0, cx = 0, cy = 0, angleDeg = 0, radius = 0, rx = 0, ry = 0;
    QVector<QPointF> points;
    bool mask = false;
    Json toJson() const;
    static RoiSpec fromJson(const Json& obj);
    QPainterPath path() const;
    void validate(QSize imageSize = {}) const;
};
struct TaskSpec {
    QUuid taskId = QUuid::createUuid();
    QString typeId;
    QVariantMap params;
    RoiSpec roi;
    bool enabled = true;
    void validate();
};
class ConfigStore {
  public:
    static Json load(QString path, bool toolbox);
    static void save(QString path, Json data);
    static Json workflow(const QVector<TaskSpec>& tasks, QString source);
    static TaskSpec decodeTask(Json obj);
    static Json defaultBox();
};
ImageFrame readImage(QString path, QString mode);
void saveImage(QString path, ImageFrame frame);
cv::Mat asBgr(ImageFrame f);
class IOperator {
  public:
    virtual ~IOperator() = default;
    virtual bool validate(const QVariantMap& params, QString& error) const = 0;
    virtual bool supportsRoi() const = 0;
    virtual bool execute(const ImageFrame& input, ImageFrame& output, const QVariantMap& params,
                         QString& error) = 0;
};
class OperatorRegistry {
  public:
    static const QVector<OperatorDescriptor>& descriptors();
    static const OperatorDescriptor& descriptor(const QString& typeId);
    static std::unique_ptr<IOperator> create(const QString& typeId);
};
ImageFrame executeTask(IOperator& op, const ImageFrame& input, const TaskSpec& task);
#ifdef BUILD_DLL

#define API Q_DECL_EXPORT
#elif defined(IMPLICIT_LOAD)
#define API Q_DECL_IMPORT
#else
#define API
#endif
constexpr int ApiVersion = 2;
extern "C" {
API int getApiVersion();
API IOperator* createOperator(const char* id);
API void destroyOperator(IOperator* op);
}
