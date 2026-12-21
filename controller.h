#pragma once
#include "core.h"
#include <atomic>
struct Request {
    int run;
    QVector<Task> tasks;
    Frame input;
    std::shared_ptr<std::atomic<bool>> stop;
};
struct Result {
    Result() = default;
    Result(int n, QUuid uuid, QString status) : run(n), id(uuid), state(status) {}
    int run = 0;
    QUuid id;
    QString state;
    Frame output;
    QString message;
    qint64 ms = 0;
};
Q_DECLARE_METATYPE(Request)
Q_DECLARE_METATYPE(Result)
class TaskWorker : public QObject {
    Q_OBJECT
  public slots:
    void execute(Request request);
  signals:
    void update(Result r);
    void finished(int run);
};
class TaskController : public QObject {
    Q_OBJECT
    QThread thread;
    QVector<Task> tasks;
    QHash<QUuid, Result> results;
    std::shared_ptr<std::atomic<bool>> token;
    Frame source;
    int run = 0;
    void invalidate(int index);

  public:
    TaskController();
    ~TaskController();
    bool busy() const { return bool(token); }
    bool cancelling() const { return busy() && token->load(); }
    void stop() {
        if (token)
            token->store(true);
    }
    const QVector<Task>& list() const { return tasks; }
    void replace(QVector<Task> items, Frame original);
    void edit(int i, Task t);
    void insert(int i, Task t);
    void remove(int i);
    void move(int i, int j);
    Frame input(int i) const;
    Result result(int i) const { return results.value(tasks.at(i).id); }
    void start(int index = -1);
  signals:
    void submit(Request request);
    void changed(Result result);
    void done(int run);
};
