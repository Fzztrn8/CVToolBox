#include "core.h"
Json ConfigStore::defaultBox() {
    QJsonArray a;
    for (auto t : OperatorRegistry::descriptors())
        a.append(Json{{"typeId", t.id.toLower()},
                      {"category", t.category},
                      {"enabled", true},
                      {"defaultParams", Json::fromVariantMap(t.params())}});
    return {{"schemaVersion", 1}, {"tools", a}};
}
Json ConfigStore::workflow(const QVector<TaskSpec>& tasks, QString source) {
    QJsonArray a;
    for (auto t : tasks)
        a.append(Json{{"id", t.taskId.toString()},
                      {"typeId", t.typeId},
                      {"params", Json::fromVariantMap(t.params)},
                      {"roi", t.roi.toJson()},
                      {"enabled", t.enabled}});
    return {{"schemaVersion", 1}, {"sourcePath", source}, {"tasks", a}};
}
TaskSpec ConfigStore::decodeTask(Json o) {
    TaskSpec t;
    t.taskId = QUuid(o.value("id").toString());
    t.typeId = o.value("typeId").toString();
    t.params = o.value("params").toObject().toVariantMap();
    t.roi = RoiSpec::fromJson(o.value("roi").toObject());
    t.enabled = o.value("enabled").toBool();
    return t;
}
Json ConfigStore::load(QString path, bool box) {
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
        auto t = OperatorRegistry::descriptor(o.value("typeId").toString());
        require(o.value("enabled").isBool() && (!o.contains(param) || o.value(param).isObject()), err);
        Json p = Json::fromVariantMap(t.params(o.value(param).toObject().toVariantMap()));
        if (p.contains("path"))
            p["path"] = resolve(p.value("path").toString());
        o[param] = p;
        if (box)
            require(o.size() == 4 && !o.value("category").toString().trimmed().isEmpty(), err);
        else {
            auto task = ConfigStore::decodeTask(o);
            require(!task.taskId.isNull() && !ids.contains(task.taskId) &&
                        (!o.contains("roi") || o.value("roi").isObject()) &&
                        o.size() == 4 + int(o.contains("roi")),
                    err);
            ids.insert(task.taskId);

            task.validate();
        }
        out.append(o);
    }
    root[key] = out;
    return root;
}
void ConfigStore::save(QString path, Json data) {
    QSaveFile f(path);
    auto bytes = QJsonDocument(data).toJson();
    require(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit(),
            trDemo("Cannot save") + " " + path);
}
