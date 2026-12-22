#include "controller.h"
class OperatorLibrary {
#ifdef EXPLICIT_LOAD
    QLibrary dll{QCoreApplication::applicationDirPath() + "/ImageOperators"};
    decltype(&getApiVersion) version = nullptr;
    decltype(&createOperator) create = nullptr;
    decltype(&destroyOperator) destroy = nullptr;
#else
    decltype(&getApiVersion) version = getApiVersion;
    decltype(&createOperator) create = createOperator;
    decltype(&destroyOperator) destroy = destroyOperator;
#endif
  public:
#ifdef EXPLICIT_LOAD
    ~OperatorLibrary() {
        if (dll.isLoaded())
            dll.unload();
    }
#endif
    ImageFrame apply(const TaskSpec& t, const ImageFrame& input) {
#ifdef EXPLICIT_LOAD
        if (!dll.isLoaded()) {
            if (!dll.load())
                throw dll.errorString();
            version = reinterpret_cast<decltype(version)>(dll.resolve("getApiVersion"));
            create = reinterpret_cast<decltype(create)>(dll.resolve("createOperator"));
            destroy = reinterpret_cast<decltype(destroy)>(dll.resolve("destroyOperator"));
        }
#endif
        require(version && create && destroy && version() == ApiVersion,
                trDemo("Invalid operator library"));
        std::unique_ptr<IOperator, decltype(destroy)> op(create(t.typeId.toUtf8()), destroy);
        require(bool(op), trDemo("Unknown operator"));
        return executeTask(*op, input, t);
    }
};
void TaskWorker::execute(ExecutionRequest req) {
    // Only the immutable snapshot and the shared stop flag cross threads.
    try {
        OperatorLibrary factory;
        require(req.mode == RunMode::All || req.tasks.size() == 1, trDemo("Invalid configuration"));
        bool cancelled = false;
        for (auto& t : req.tasks) {
            TaskResult r{req.runId, t.taskId, "Running"};
            if (cancelled || req.cancelToken->load()) {
                r.state = t.enabled ? "Cancelled" : "Skipped";
                emit resultReady(r);
                continue;
            }
            if (!t.enabled) {
                r.state = "Skipped";
                emit resultReady(r);
                continue;
            }
            emit resultReady(r);
            QElapsedTimer timer;
            timer.start();
            r.state = "Failed";
            try {
                req.input = factory.apply(t, req.input);
                r.output = req.input;
                r.state = "Success";
            } catch (const QString& s) {
                r.message = s;
            } catch (const cv::Exception& e) {
                r.message = QString::fromUtf8(e.what());
            } catch (const std::exception& e) {
                r.message = QString::fromUtf8(e.what());
            } catch (...) {
                r.message = trDemo("Unknown error");
            }
            r.durationMs = timer.elapsed();
            emit resultReady(r);
            if (r.state == "Failed")
                break;
            cancelled = req.cancelToken->load();
        }
    } catch (...) {
        TaskResult error(req.runId, req.tasks.isEmpty() ? QUuid() : req.tasks.first().taskId, "Failed");
        error.message = trDemo("Unknown error");
        emit resultReady(error);
    }
    emit runFinished(req.runId);
}
TaskController::TaskController() {
    qRegisterMetaType<ExecutionRequest>();
    qRegisterMetaType<TaskResult>();
    auto worker = new TaskWorker;
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &TaskController::submit, worker, &TaskWorker::execute, Qt::QueuedConnection);
    connect(
        worker, &TaskWorker::resultReady, this,
        [this](TaskResult r) {
            if (busy() && runId == r.runId) {
                if (modeActive == RunMode::OpenSource || modeActive == RunMode::ExportResult) {
                    if (modeActive == RunMode::OpenSource && r.state == "Success") {
                        source = r.output;
                        results.clear();
                    }
                    emit fileResult(modeActive, filePath, r);
                    return;
                }
                results[r.taskId] = r;
                emit changed(r);
            }
        },
        Qt::QueuedConnection);
    connect(
        worker, &TaskWorker::runFinished, this,
        [this](int n) {
            if (n == runId) {
                token.reset();
                emit done(n);
            }
        },
        Qt::QueuedConnection);
    thread.start();
}
TaskController::~TaskController() {
    shutdown();
}
void TaskController::shutdown() {
    stop();
    thread.quit();
    thread.wait();
}
void TaskController::invalidate(int i) {
    for (; i < tasks.size(); ++i)
        results.remove(tasks[i].taskId);
}
void TaskController::replace(QVector<TaskSpec> items, ImageFrame original) {
    if (busy())
        return;
    QSet<QUuid> ids;
    for (auto& t : items) {
        require(!t.taskId.isNull() && !ids.contains(t.taskId), trDemo("Invalid configuration"));
        ids.insert(t.taskId);
        t.validate();
    }
    tasks = items;
    source = original;
    results.clear();
}
void TaskController::edit(int i, TaskSpec t) {
    if (busy())
        return;
    require(i >= 0 && i < tasks.size(), trDemo("Invalid configuration"));
    t.validate();
    invalidate(i);
    t.taskId = tasks[i].taskId;
    tasks[i] = t;
}
void TaskController::add(int i, TaskSpec t) {
    if (busy())
        return;
    require(i >= 0 && i <= tasks.size(), trDemo("Invalid configuration"));
    t.validate();
    invalidate(i);
    t.taskId = QUuid::createUuid();
    tasks.insert(i, t);
}
void TaskController::remove(int i) {
    if (!busy() && i >= 0 && i < tasks.size()) {
        invalidate(i);
        tasks.remove(i);
    }
}
void TaskController::move(int i, int j) {
    if (!busy() && i != j && i >= 0 && j >= 0 && i < tasks.size() && j < tasks.size()) {
        invalidate(qMin(i, j));
        tasks.move(i, j);
    }
}
ImageFrame TaskController::input(int i) const {
    if (i >= 0 && tasks[i].typeId == "read")
        return {};
    for (int j = i - 1; j >= 0; --j)
        if (tasks[j].enabled)
            return result(j).output;
    return source;
}
void TaskController::start(int i) {
    require(i >= -1 && i < tasks.size(), trDemo("No enabled task"));
    run(i < 0 ? RunMode::All : RunMode::Current, i < 0 ? QUuid() : tasks[i].taskId);
}
void TaskController::editTask(QUuid id, TaskSpec t) {
    for (int i = 0; i < tasks.size(); ++i)
        if (tasks[i].taskId == id) {
            edit(i, t);
            return;
        }
}
void TaskController::copy(int i) {
    if (!busy() && i >= 0 && i < tasks.size())
        clipboard = tasks[i];
}
void TaskController::paste(int i) {
    if (canPaste())
        add(i, clipboard);
}
void TaskController::run(RunMode mode, QUuid id) {
    require(!busy(), trDemo("Running"));
    require(mode == RunMode::Current || mode == RunMode::All, trDemo("Invalid configuration"));
    int i = -1;
    if (mode == RunMode::Current) {
        for (int j = 0; j < tasks.size(); ++j)
            if (tasks[j].taskId == id) {
                i = j;
                break;
            }
        require(i >= 0 && tasks[i].enabled, trDemo("No enabled task"));
    }
    QVector<TaskSpec> snapshot = i < 0 ? tasks : QVector<TaskSpec>{tasks.at(i)};
    require(std::any_of(snapshot.begin(), snapshot.end(), [](const TaskSpec& t) { return t.enabled; }),
            trDemo("No enabled task"));
    for (auto& task : snapshot) {
        if (!task.enabled)
            continue;
        task.validate();
    }
    auto frame = input(i);
    if (i >= 0)
        require(tasks[i].typeId == "read" || !frame.empty(),
                trDemo("Open an image or run previous tasks first"));
    // Published inputs and cached outputs must never alias a writable worker buffer.
    frame.mat = frame.mat.clone();
    invalidate(qMax(i, 0));
    dispatch(mode, snapshot, frame);
}
void TaskController::openSource(QString path) {
    require(!busy(), trDemo("Running"));
    TaskSpec task;
    task.typeId = "read";
    task.params = {{"path", path}, {"mode", "Auto"}};
    filePath = path;
    dispatch(RunMode::OpenSource, {task}, {});
}
void TaskController::exportResult(QString path, int index) {
    require(!busy(), trDemo("Running"));
    require(index >= 0 && index < tasks.size() && !result(index).output.empty(),
            trDemo("Missing input"));
    TaskSpec task;
    task.typeId = "save";
    task.params = {{"path", path}};
    filePath = path;
    auto frame = result(index).output;
    frame.mat = frame.mat.clone();
    dispatch(RunMode::ExportResult, {task}, frame);
}
void TaskController::dispatch(RunMode mode, QVector<TaskSpec> snapshot, ImageFrame frame) {
    require(thread.isRunning(), trDemo("Invalid configuration"));
    modeActive = mode;
    token = std::make_shared<std::atomic<bool>>(false);
    emit submit({++runId, mode, snapshot, frame, token});
}
