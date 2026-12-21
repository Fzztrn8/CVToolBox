#include "controller.h"
class Factory {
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
    Frame apply(Task t, Frame input) {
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
        std::unique_ptr<IOperator, decltype(destroy)> op(create(t.type.toUtf8()), destroy);
        require(bool(op), trDemo("Unknown operator"));
        return op->execute(input, t.params, t.roi);
    }
};
void TaskWorker::execute(Request req) {
    Factory factory;
    for (auto& t : req.tasks) {
        Result r{req.run, t.id, "Running"};
        if (req.stop->load()) {
            r.state = "Cancelled";
            emit update(r);
            break;
        }
        if (!t.enabled) {
            r.state = "Skipped";
            emit update(r);
            continue;
        }
        emit update(r);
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
        r.ms = timer.elapsed();
        emit update(r);
        if (r.state == "Failed")
            break;
        // Cancellation is observed at the next boundary, preserving completed outputs.
    }
    emit finished(req.run);
}
TaskController::TaskController() {
    qRegisterMetaType<Request>();
    qRegisterMetaType<Result>();
    auto worker = new TaskWorker;
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &TaskController::submit, worker, &TaskWorker::execute, Qt::QueuedConnection);
    connect(
        worker, &TaskWorker::update, this,
        [this](Result r) {
            if (busy() && run == r.run) {
                results[r.id] = r;
                emit changed(r);
            }
        },
        Qt::QueuedConnection);
    connect(
        worker, &TaskWorker::finished, this,
        [this](int n) {
            if (n == run) {
                token.reset();
                emit done(n);
            }
        },
        Qt::QueuedConnection);
    thread.start();
}
TaskController::~TaskController() {
    stop();
    thread.quit();
    thread.wait();
}
void TaskController::invalidate(int i) {
    for (; i < tasks.size(); ++i)
        results.remove(tasks[i].id);
}
void TaskController::replace(QVector<Task> items, Frame original) {
    if (busy())
        return;
    tasks = items;
    source = original;
    results.clear();
}
void TaskController::edit(int i, Task t) {
    if (busy())
        return;
    invalidate(i);
    tasks[i] = t;
}
void TaskController::insert(int i, Task t) {
    if (busy())
        return;
    invalidate(i);
    t.id = QUuid::createUuid();
    tasks.insert(i, t);
}
void TaskController::remove(int i) {
    if (!busy()) {
        invalidate(i);
        tasks.remove(i);
    }
}
void TaskController::move(int i, int j) {
    if (!busy() && i != j) {
        invalidate(qMin(i, j));
        tasks.move(i, j);
    }
}
Frame TaskController::input(int i) const {
    if (i >= 0 && tasks[i].type == "read")
        return {};
    for (int j = i - 1; j >= 0; --j)
        if (tasks[j].enabled)
            return result(j).output;
    return source;
}
void TaskController::start(int i) {
    require(!busy(), trDemo("Running"));
    QVector<Task> snapshot = i < 0 ? tasks : QVector<Task>{tasks.at(i)};
    require(std::any_of(snapshot.begin(), snapshot.end(), [](const Task& t) { return t.enabled; }),
            trDemo("No enabled task"));
    auto frame = input(i);
    if (i >= 0)
        require(tasks[i].type == "read" || !frame.empty(),
                trDemo("Open an image or run previous tasks first"));
    frame.mat = frame.mat.clone();
    invalidate(qMax(i, 0));
    token = std::make_shared<std::atomic<bool>>(false);
    emit submit({++run, snapshot, frame, token});
}
