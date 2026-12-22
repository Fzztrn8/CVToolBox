#pragma once
#include "core.h"
#include <atomic>
enum class RunMode { Current, All, OpenSource, ExportResult };
enum class RunState { Idle, Running, Cancelling };
struct ExecutionRequest {
    int runId;
    RunMode mode;
    QVector<TaskSpec> tasks;
    ImageFrame input;
    std::shared_ptr<std::atomic<bool>> cancelToken;
};
struct TaskResult {
    TaskResult() = default;
    TaskResult(int n, QUuid uuid, QString status) : runId(n), taskId(uuid), state(status) {}
    int runId = 0;
    QUuid taskId;
    QString state;
    ImageFrame output;
    QString message;
    qint64 durationMs = 0;
};
Q_DECLARE_METATYPE(ExecutionRequest)
Q_DECLARE_METATYPE(TaskResult)
class TaskWorker : public QObject {
    Q_OBJECT
  public slots:
    void execute(ExecutionRequest request);
  signals:
    void resultReady(TaskResult r);
    void runFinished(int runId);
};
class TaskController : public QObject {
    Q_OBJECT
    QThread thread;
    QVector<TaskSpec> tasks;
    QHash<QUuid, TaskResult> results;
    std::shared_ptr<std::atomic<bool>> token;
    ImageFrame source;
    int runId = 0;
    RunMode modeActive = RunMode::All;
    QString filePath;
    void invalidate(int index);

  public:
    TaskController();
    ~TaskController();
    RunState state() const {
        return !token ? RunState::Idle : token->load() ? RunState::Cancelling : RunState::Running;
    }
    bool busy() const { return state() != RunState::Idle; }
    int currentRunId() const { return runId; }
    bool cancelling() const { return busy() && token->load(); }
    void stop() {
        if (token)
            token->store(true);
    }
    const QVector<TaskSpec>& list() const { return tasks; }
    void replace(QVector<TaskSpec> items, ImageFrame original);
    void edit(int i, TaskSpec t);

    void remove(int i);
    void move(int i, int j);
    ImageFrame input(int i) const;
    TaskResult result(int i) const { return results.value(tasks.at(i).taskId); }
    void start(int index = -1);
    void run(RunMode mode, QUuid taskId = {});
    void openSource(QString path);
    void exportResult(QString path, int index);
    RunMode activeMode() const { return modeActive; }
    void shutdown();

  private:
    void dispatch(RunMode mode, QVector<TaskSpec> snapshot, ImageFrame frame);

  public:
    void editTask(QUuid id, TaskSpec t);
    void add(int i, TaskSpec task);
    void copy(int i);
    bool canPaste() const { return !clipboard.typeId.isEmpty(); }
    void paste(int i);

  private:
    TaskSpec clipboard;
  signals:
    void submit(ExecutionRequest request);
    void changed(TaskResult result);
    void fileResult(RunMode mode, QString path, TaskResult result);
    void done(int run);
};
