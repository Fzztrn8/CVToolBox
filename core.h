#pragma once
#include <QPainterPath>
#include <QtCore>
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
enum class Format { Gray, BGR, RGB, HSV };
struct Frame {
    Frame() = default;
    Frame(cv::Mat data, Format fmt) : mat(data), format(fmt) {}
    cv::Mat mat;
    Format format = Format::BGR;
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
struct Tool {
    Tool(QString name, QString group, QList<Param> params, bool supportsMask = true)
        : id(name), category(group), fields(params), mask(supportsMask) {}
    QString id, category;
    QList<Param> fields;
    bool mask = true;
    Json params(Json overrides = {}) const;
};
const QVector<Tool>& registry();
const Tool& tool(QString id);
struct Task {
    Task() = default;
    Task(QUuid uuid, QString name, Json parameters, Json region, bool on)
        : id(uuid), type(name), params(parameters), roi(region), enabled(on) {}
    QUuid id = QUuid::createUuid();
    QString type;
    Json params, roi;
    bool enabled = true;
};
QPainterPath geometry(Json roi);
QVector<QPointF> vertices(Json roi);
void checkRoi(Json roi, QSize size = {});
Json loadConfig(QString path, bool box);
void saveConfig(QString path, Json data);
Json workflow(const QVector<Task>& tasks, QString source);
Task decodeTask(Json obj);
Json defaultBox();
Frame readImage(QString path, QString mode);
void saveImage(QString path, Frame frame);
cv::Mat asBgr(Frame f);
struct IOperator {
    virtual ~IOperator() {}
    virtual Frame execute(const Frame& input, const Json& params, const Json& roi) = 0;
};
#ifdef BUILD_DLL
#define API Q_DECL_EXPORT
#elif defined(IMPLICIT_LOAD)
#define API Q_DECL_IMPORT
#else
#define API
#endif
constexpr int ApiVersion = 1;
extern "C" {
API int getApiVersion();
API IOperator* createOperator(const char* id);
API void destroyOperator(IOperator* op);
}
