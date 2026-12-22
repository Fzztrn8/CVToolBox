#pragma once
#include "controller.h"
#include "ui_mainwindow.h"
#include "view.h"
class MainWindow : public QMainWindow {
    friend class DemoTests;
    TaskController ctrl;
    Ui::MainWindow ui;
    Toolbox* tree = nullptr;
    TaskList* list = nullptr;
    ImageView* view = nullptr;
    QPlainTextEdit* logs = nullptr;
    QScrollArea* panel = nullptr;
    QToolBar* bar = nullptr;
    QMenu* files = nullptr;
    QMap<QString, QMenu*> menus;
    QMenu* roiMenu = new QMenu(this);
    QMap<QString, QAction*> actions;
    QMap<QString, QLabel*> labels;
    QTranslator translator;
    Json box = ConfigStore::defaultBox();
    QString source;

    bool closing = false;
    QElapsedTimer elapsed;
    QMap<QString, int> counts;
    int row() const { return list->currentRow(); }
    TaskSpec current() const { return ctrl.list().at(row()); }
    void log(QString text, QString level = "INFO", int runId = 0, QUuid taskId = {},
             qint64 durationMs = 0) {

        logs->appendPlainText(
            QString("%1 [%2] runId=%3 taskId=%4 durationMs=%5  %6")
                .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"), level)
                .arg(runId)
                .arg(taskId.isNull() ? QString("-") : taskId.toString())
                .arg(durationMs)
                .arg(text.simplified()));
        statusBar()->showMessage(text, 5000);
    }
    template <typename F> void guard(F fn) {
        try {
            fn();
        } catch (QString s) {
            log(trDemo("Error") + "  " + s, "ERROR", 0, row() < 0 ? QUuid() : current().taskId);
        } catch (const std::exception& e) {
            log(trDemo("Error") + "  " + QString::fromUtf8(e.what()), "ERROR");
        }
    }
    template <typename F> QAction* action(QString key, F fn, QMenu* menu = nullptr) {
        auto a = actions.value(key);
        if (!a) {
            a = new QAction(this);
            actions[key] = a;
            if (menu)
                menu->addAction(a);
        }
        connect(a, &QAction::triggered, this, [this, fn] { guard(fn); });
        return a;
    }
    void fillTools();
    void addTool(int n, int i);
    void states();
    void display();
    void refresh(int i);
    void change(QString key, QVariant value);
    QString imagePath(bool save);
    void showTask();
    void context(QPoint pos);
    void config(bool tools, bool save);
    void onRunClicked(int i);
    void beginRun();
    void showResult(TaskResult r);
    void retranslateUi();
    void changeEvent(QEvent* e) override;
    void language(QString code);
    void closeEvent(QCloseEvent* e) override;

  public:
    MainWindow();
};
