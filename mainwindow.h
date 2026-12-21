#pragma once
#include "controller.h"
#include "view.h"
class Toolbox : public QTreeWidget {
    void startDrag(Qt::DropActions) override {
        auto item = currentItem();
        if (!item || !item->parent())
            return;
        auto mime = new QMimeData;
        mime->setData("application/x-tool", item->data(0, Qt::UserRole).toByteArray());
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.exec(Qt::CopyAction);
    }
};
class TaskList : public QListWidget {
    void startDrag(Qt::DropActions) override {
        if (currentRow() < 0)
            return;
        auto mime = new QMimeData;
        mime->setData("application/x-task", QByteArray::number(currentRow()));
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.exec(Qt::CopyAction);
    }

  public:
    std::function<void(int, int, bool)> dropped;
    TaskList() {
        setDragDropMode(DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->source() == this || e->mimeData()->hasFormat("application/x-tool"))
            e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent* e) override { e->acceptProposedAction(); }
    void dropEvent(QDropEvent* e) override {
        auto item = itemAt(e->pos());
        int i = item ? row(item) + int(e->pos().y() > visualItemRect(item).center().y()) : count();
        bool internal = e->source() == this;
        if (!internal && !e->mimeData()->hasFormat("application/x-tool"))
            return;
        int from = internal ? currentRow() : e->mimeData()->data("application/x-tool").toInt();
        // Own the reorder, prevent the base view from removing the source.
        e->setDropAction(Qt::CopyAction);
        e->accept();
        dropped(from, i, internal);
    }
};
class MainWindow : public QMainWindow {
    friend class DemoTests;
    TaskController ctrl;
    Toolbox* tree = new Toolbox;
    TaskList* list = new TaskList;
    View* view = new View;
    QPlainTextEdit* logs = new QPlainTextEdit;
    QScrollArea* panel = new QScrollArea;
    QToolBar* bar = addToolBar("Demo");
    QMenu* files = menuBar()->addMenu("");
    QMenu* roiMenu = new QMenu(this);
    QMap<QString, QAction*> actions;
    QMap<QString, QLabel*> labels;
    QTranslator translator;
    Json box = defaultBox();
    QString source;
    Task copied;
    bool closing = false;
    QElapsedTimer elapsed;
    QMap<QString, int> counts;
    int row() const { return list->currentRow(); }
    Task current() const { return ctrl.list().at(row()); }
    void log(QString text) {
        logs->appendPlainText(QTime::currentTime().toString("HH:mm:ss.zzz") + "   " + text);
        statusBar()->showMessage(text, 5000);
    }
    template <typename F> void guard(F fn) {
        try {
            fn();
        } catch (QString s) {
            log(trDemo("Error") + "  " + s);
        } catch (const std::exception& e) {
            log(trDemo("Error") + "  " + QString::fromUtf8(e.what()));
        }
    }
    QWidget* group(QString key, QWidget* content) {
        auto w = new QWidget;
        auto layout = new QVBoxLayout(w);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto title = new QLabel;
        labels[key] = title;
        title->setObjectName("section");
        layout->addWidget(title);
        layout->addWidget(content);
        return w;
    }
    template <typename F> QAction* action(QString key, F fn, QMenu* menu = nullptr) {
        auto a = new QAction(this);
        actions[key] = a;
        if (menu)
            menu->addAction(a);
        else
            bar->addAction(a);
        connect(a, &QAction::triggered, this, [this, fn] { guard(fn); });
        return a;
    }
    void fillTools() {
        tree->clear();
        QTreeWidgetItem* group = nullptr;
        QString lastCategory;
        int i = -1;
        for (auto v : box.value("tools").toArray()) {
            ++i;
            auto obj = v.toObject();
            if (!obj.value("enabled").toBool())
                continue;
            auto category = obj.value("category").toString();
            if (category != lastCategory) {
                auto root = new QTreeWidgetItem(tree, {trDemo(category)});
                root->setFlags(Qt::ItemIsEnabled);
                auto font = root->font(0);
                font.setBold(true);
                root->setFont(0, font);
                group = root;
                lastCategory = category;
            }
            auto leaf = new QTreeWidgetItem(group, {trDemo(tool(obj.value("typeId").toString()).id)});
            leaf->setData(0, Qt::UserRole, QByteArray::number(i));
        }
        tree->expandAll();
    }
    void addTool(int n, int i) {
        if (ctrl.busy())
            return;
        auto obj = box.value("tools").toArray().at(n).toObject();
        if (obj.isEmpty())
            return;
        Task t;
        t.type = obj.value("typeId").toString();
        t.params = obj.value("defaultParams").toObject();
        ctrl.insert(i, t);
        refresh(i);
    }
    void states() {
        QSignalBlocker block(list);
        for (int i = 0; i < list->count(); ++i) {
            auto t = ctrl.list().at(i);
            auto item = list->item(i);
            auto state = ctrl.result(i).state;
            if (state.isEmpty())
                state = t.enabled ? "Waiting" : "Skipped";
            item->setCheckState(t.enabled ? Qt::Checked : Qt::Unchecked);
            item->setFlags((item->flags() | Qt::ItemIsUserCheckable)
                               .setFlag(Qt::ItemIsUserCheckable, !ctrl.busy()));
            item->setText(QString("%1   %2    ·    %3")
                              .arg(i + 1, 2, 10, QChar('0'))
                              .arg(trDemo(tool(t.type).id), trDemo(state)));
            item->setForeground(QColor(state == "Failed"    ? "#c03935"
                                       : state == "Success" ? "#087d64"
                                       : state == "Running" ? "#126ad6"
                                                            : "#37485e"));
        }
    }
    void display() {
        bool idle = !ctrl.busy(), selected = row() >= 0,
             valid = selected && !ctrl.result(row()).output.empty();
        actions["Result"]->setEnabled(valid);
        if (!valid)
            actions["Result"]->setChecked(false);
        bool output = actions["Result"]->isChecked();
        Frame frame = output ? ctrl.result(row()).output : ctrl.input(row());
        bool editable = idle && selected && !output && !frame.empty();
        view->showFrame(frame, selected ? current().roi : Json{}, editable);
        actions["ROI"]->setEnabled(editable);
        actions["Export"]->setEnabled(idle && valid);
        actions["Run current"]->setEnabled(idle && selected);
        actions["Run all"]->setEnabled(idle);
        actions["Stop"]->setEnabled(ctrl.busy() && !ctrl.cancelling());
        actions["Open image"]->setEnabled(idle);
        files->setEnabled(idle);
        tree->setEnabled(idle);
        panel->setEnabled(idle);
        list->setDragEnabled(idle);
        list->setAcceptDrops(idle);
        if (editable)
            guard([&] { checkRoi(current().roi, {frame.mat.cols, frame.mat.rows}); });
    }
    void refresh(int i) {
        {
            QSignalBlocker block(list);
            list->clear();
            for (int j = 0; j < ctrl.list().size(); ++j)
                list->addItem("");
            list->setCurrentRow(qMin(i, list->count() - 1));
        }
        states();
        actions["Result"]->setChecked(false);
        parameters();
        display();
    }
    void change(QString key, QJsonValue value) {
        if (row() < 0 || ctrl.busy())
            return;
        auto t = current();
        if (t.params.value(key) == value)
            return;
        t.params[key] = value;
        try {
            t.params = tool(t.type).params(t.params);
        } catch (QString s) {
            log(trDemo("Error") + "  " + s);
            QTimer::singleShot(0, this, [this] { parameters(); });
            return;
        }
        ctrl.edit(row(), t);
        states();
        display();
    }
    QString imagePath(bool save) {
        auto filter = QString("*.png *.jpg *.jpeg *.bmp *.tif *.tiff");
        return save ? QFileDialog::getSaveFileName(this, trDemo("Save"), "result.png", filter)
                    : QFileDialog::getOpenFileName(this, trDemo("Read"), {}, filter);
    }
    void parameters() {
        auto old = panel->takeWidget();
        if (old) {
            old->hide();
            old->deleteLater();
        }
        auto body = new QWidget;
        auto form = new QFormLayout(body);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        panel->setWidget(body);
        if (row() < 0) {
            form->addRow(new QLabel(trDemo("Drag or double-click a tool")));
            return;
        }
        auto t = current();
        auto spec = tool(t.type);
        form->addRow(new QLabel("<b>" + trDemo(spec.id) + "</b>"));
        for (auto f : spec.fields) {
            auto v = t.params.value(f.key);
            auto name = trDemo(f.key);
            if (!f.choices.isEmpty()) {
                auto combo = new QComboBox;
                for (auto s : f.choices)
                    combo->addItem(trDemo(s), s);
                combo->setCurrentIndex(combo->findData(v.toString()));
                connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                        [=](int) { change(f.key, combo->currentData().toString()); });
                form->addRow(name, combo);
            } else if (f.key == "path") {
                auto layout = new QHBoxLayout;
                auto line = new QLineEdit(v.toString());
                auto button = new QPushButton("…");
                button->setFixedWidth(34);
                layout->addWidget(line);
                layout->addWidget(button);
                connect(line, &QLineEdit::editingFinished, this, [=] {
                    if (row() >= 0 && current().id == t.id)
                        change(f.key, line->text().isEmpty()
                                          ? QString()
                                          : QFileInfo(line->text()).absoluteFilePath());
                });
                connect(button, &QPushButton::clicked, this, [=] {
                    auto p = imagePath(t.type == "save");
                    if (!p.isEmpty()) {
                        line->setText(p);
                        change(f.key, p);
                    }
                });
                form->addRow(name, layout);
            } else {
                auto spin = new QDoubleSpinBox;
                spin->setDecimals(f.decimal ? 4 : 0);
                spin->setRange(f.min, f.max);
                spin->setKeyboardTracking(false);
                if (f.key == "ksize" && t.type != "mean")
                    spin->setSingleStep(2);
                spin->setValue(v.toDouble());
                connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [=](double d) {
                    if (row() >= 0 && current().id == t.id)
                        change(f.key, d);
                });
                form->addRow(name, spin);
            }
        }
        auto mask = new QCheckBox(trDemo("Apply only inside ROI"));
        mask->setChecked(t.roi.value("mask").toBool());
        mask->setEnabled(spec.mask && t.roi.value("enabled").toBool());
        mask->setToolTip(trDemo(spec.mask ? "Draw ROI on input first" : "Mask unavailable"));
        connect(mask, &QCheckBox::clicked, this, [this](bool on) {
            auto t = current();
            t.roi["mask"] = on;
            ctrl.edit(row(), t);
            states();
            display();
        });
        form->addRow(mask);
    }
    void context(QPoint pos) {
        if (ctrl.busy())
            return;
        QMenu menu;
        auto copy = menu.addAction(trDemo("Copy"));
        auto paste = menu.addAction(trDemo("Paste"));
        auto del = menu.addAction(trDemo("Delete"));
        copy->setEnabled(row() >= 0);
        paste->setEnabled(!copied.type.isEmpty());
        del->setEnabled(row() >= 0);
        auto a = menu.exec(list->viewport()->mapToGlobal(pos));
        int i = row();
        if (a == copy)
            copied = current();
        if (a == paste) {
            ctrl.insert(i + 1, copied);
            refresh(i + 1);
        }
        if (a == del) {
            ctrl.remove(i);
            refresh(i);
        }
    }
    void config(bool tools, bool save) {
        auto name = tools ? "toolbox.json" : "workflow.json";
        auto path = save ? QFileDialog::getSaveFileName(this, trDemo("Save"), name, "JSON (*.json)")
                         : QFileDialog::getOpenFileName(this, trDemo("Open"), {}, "JSON (*.json)");
        if (path.isEmpty())
            return;
        if (save)
            saveConfig(path, tools ? box : workflow(ctrl.list(), source));
        else {
            auto obj = loadConfig(path, tools);
            if (tools) {
                box = obj;
                fillTools();
            } else {
                QVector<Task> tasks;
                for (auto v : obj.value("tasks").toArray())
                    tasks << decodeTask(v.toObject());
                source = obj.value("sourcePath").toString();
                ctrl.replace(tasks, {});
                refresh(0);
                if (!source.isEmpty() &&
                    QMessageBox::question(this, trDemo("Open image"), source) == QMessageBox::Yes) {
                    ctrl.replace(tasks, readImage(source, "Auto"));
                    display();
                }
            }
        }
        log(trDemo(save ? "Saved" : "Loaded") + "  " + path);
    }
    void run(int i) {
        ctrl.start(i);
        counts.clear();
        elapsed.start();
        states();
        display();
    }
    void retranslateUi() {
        setWindowTitle(trDemo("OpenCV Image Preprocessing") + "  ·  0.3");
        files->setTitle(trDemo("File"));
        for (auto key : actions.keys())
            actions[key]->setText(trDemo(key));
        for (auto key : labels.keys())
            labels[key]->setText(trDemo(key));
        fillTools();
        states();
        parameters();
        display();
    }
    void changeEvent(QEvent* e) override {
        QMainWindow::changeEvent(e);
        if (e->type() == QEvent::LanguageChange && actions.contains("Stop"))
            retranslateUi();
    }
    void language(QString code) {
        qApp->removeTranslator(&translator);
        if (translator.load(":/" + code + ".qm"))
            qApp->installTranslator(&translator);
    }
    void closeEvent(QCloseEvent* e) override {
        if (ctrl.busy()) {
            closing = true;
            ctrl.stop();
            e->ignore();
        } else
            e->accept();
    }

  public:
    MainWindow() {
        resize(1280, 820);
        auto split = new QSplitter;
        auto right = new QSplitter(Qt::Vertical);
        auto main = new QSplitter(Qt::Vertical);
        right->addWidget(group("Tasks", list));
        right->addWidget(group("Parameters", panel));
        split->addWidget(group("Toolbox", tree));
        split->addWidget(view);
        split->addWidget(right);
        split->setSizes({200, 740, 340});
        split->setStretchFactor(1, 1);
        main->addWidget(split);
        main->addWidget(group("Activity", logs));
        main->setSizes({660, 125});
        main->setStretchFactor(0, 1);
        setCentralWidget(main);
        logs->setReadOnly(true);
        logs->setMaximumBlockCount(2000);
        panel->setWidgetResizable(true);
        tree->setHeaderHidden(true);
        tree->setDragEnabled(true);
        tree->setIndentation(15);
        tree->setExpandsOnDoubleClick(true);
        list->setContextMenuPolicy(Qt::CustomContextMenu);
        list->dropped = [this](int from, int to, bool internal) {
            if (ctrl.busy())
                return;
            if (internal) {
                if (from < 0)
                    return;
                if (to > from)
                    --to;
                ctrl.move(from, to);
                refresh(to);
            } else
                addTool(from, to);
        };
        connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
            if (item->parent())
                addTool(item->data(0, Qt::UserRole).toInt(), list->count());
        });
        connect(list, &QListWidget::customContextMenuRequested, this, &MainWindow::context);
        connect(list, &QListWidget::currentRowChanged, this, [this] {
            actions["Result"]->setChecked(false);
            parameters();
            display();
        });
        connect(list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
            int i = list->row(item);
            auto t = ctrl.list().at(i);
            t.enabled = item->checkState() == Qt::Checked;
            ctrl.edit(i, t);
            states();
            display();
        });
        connect(view, &View::status, this, [this](QString s) { statusBar()->showMessage(s); });
        auto editRoi = [this](Json roi) {
            if (row() < 0)
                return;
            auto t = current();
            t.roi = roi;
            ctrl.edit(row(), t);
            states();
            parameters();
            display();
        };
        connect(view, &View::edited, this, editRoi);
        action("Load toolbox", [this] { config(true, false); }, files);
        action("Save toolbox", [this] { config(true, true); }, files);
        action("Load workflow", [this] { config(false, false); }, files);
        action("Save workflow", [this] { config(false, true); }, files);
        auto langs = menuBar()->addMenu("中文 / English");
        langs->addAction("简体中文", this, [this] { language("zh_CN"); });
        langs->addAction("English", this, [this] { language("en_US"); });
        bar->setMovable(false);
        action("Open image", [this] {
            auto path = imagePath(false);
            if (path.isEmpty())
                return;
            auto f = readImage(path, "Auto");
            source = path;
            ctrl.replace(ctrl.list(), f);
            refresh(row());
            log(path);
        });
        action("Export", [this] {
            auto p = imagePath(true);
            if (!p.isEmpty()) {
                saveImage(p, ctrl.result(row()).output);
                log(trDemo("Saved") + "  " + p);
            }
        });
        bar->addSeparator();
        action("Run current", [this] { run(row()); });
        auto all = action("Run all", [this] { run(-1); });
        all->setShortcut(Qt::Key_F5);
        bar->widgetForAction(all)->setObjectName("primary");
        action("Stop", [this] {
            ctrl.stop();
            display();
            log(trDemo("Cancelling"));
        });
        bar->addSeparator();
        action("Result", [this] { display(); })->setCheckable(true);
        action("Fit", [this] { view->fit(); });
        auto roi = action("ROI", [] {});
        roi->setMenu(roiMenu);
        static_cast<QToolButton*>(bar->widgetForAction(roi))->setPopupMode(QToolButton::InstantPopup);
        for (QString s : QStringList{"rect", "rotated", "circle", "ellipse", "polygon"})
            action(
                s,
                [this, s] {
                    view->begin(s);
                    statusBar()->showMessage(trDemo(s == "polygon"
                                                        ? "Click vertices and double-click to finish"
                                                        : "Drag to draw, Esc to cancel"));
                },
                roiMenu);
        action("Clear ROI", [editRoi] { editRoi({}); }, roiMenu);
        connect(&ctrl, &TaskController::changed, this, [this](Result r) {
            states();
            counts[r.state]++;
            log(QString("#%1  %2  [%3]  %4 ms  %5")
                    .arg(r.run)
                    .arg(r.id.toString(), trDemo(r.state))
                    .arg(r.ms)
                    .arg(r.message));
            if (row() >= 0 && !r.output.empty()) {
                int previous = row() - 1;
                while (previous >= 0 && !ctrl.list()[previous].enabled)
                    --previous;
                if (current().id == r.id || (previous >= 0 && ctrl.list()[previous].id == r.id))
                    display();
            }
        });
        connect(&ctrl, &TaskController::done, this, [this](int run) {
            log(QString("#%1   %2 %3   %4 %5   %6 %7   ·   %8 ms")
                    .arg(run)
                    .arg(trDemo("Success"))
                    .arg(counts["Success"])
                    .arg(trDemo("Failed"))
                    .arg(counts["Failed"])
                    .arg(trDemo("Cancelled"))
                    .arg(counts["Cancelled"])
                    .arg(elapsed.elapsed()));
            states();
            if (row() >= 0 && !ctrl.result(row()).output.empty())
                actions["Result"]->setChecked(true);
            display();
            if (closing)
                close();
        });
        setStyleSheet(
            "QMainWindow,QSplitter{background:#dce4ee} QWidget{font-size:14px;color:#233850} "
            "QToolBar{background:white;padding:6px;spacing:5px;border:0} "
            "QToolButton{border:0;border-radius:4px;padding:7px 12px} "
            "QToolButton:hover,QToolButton:checked{background:#dceafe} "
            "QToolButton#primary{background:#1766c6;color:white} QToolButton:disabled{color:#95a1b1} "
            "QLabel#section{font-weight:bold;background:#edf3fa;padding:8px 12px} "
            "QTreeWidget,QListWidget,QScrollArea,QPlainTextEdit{background:white;border:0;padding:4px} "
            "QTreeWidget::item,QListWidget::item{padding:5px} "
            "QTreeWidget::item:selected,QListWidget::item:selected{background:#dceafe;color:#174782} "
            "QLineEdit,QComboBox,QDoubleSpinBox{padding:4px} QStatusBar{background:#f1f5fa}");
        language("zh_CN");
        retranslateUi();
    }
};
