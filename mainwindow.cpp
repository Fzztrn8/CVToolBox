#include "mainwindow.h"

void MainWindow::fillTools() {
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
        auto leaf = new QTreeWidgetItem(
            group, {trDemo(OperatorRegistry::descriptor(obj.value("typeId").toString()).id)});
        leaf->setData(0, Qt::UserRole, i);
        leaf->setData(0, Qt::UserRole + 1, obj.value("typeId").toString());
    }
    tree->expandAll();
}

void MainWindow::addTool(int n, int i) {
    if (ctrl.busy())
        return;
    auto obj = box.value("tools").toArray().at(n).toObject();
    if (obj.isEmpty())
        return;
    TaskSpec t;
    t.typeId = obj.value("typeId").toString();
    t.params = obj.value("defaultParams").toObject().toVariantMap();
    ctrl.add(i, t);
    refresh(i);
}

void MainWindow::states() {
    QSignalBlocker block(list);
    for (int i = 0; i < list->count(); ++i) {
        auto t = ctrl.list().at(i);
        auto item = list->item(i);
        auto state = ctrl.result(i).state;
        if (state.isEmpty())
            state = t.enabled ? "Waiting" : "Skipped";
        item->setCheckState(t.enabled ? Qt::Checked : Qt::Unchecked);
        item->setFlags(
            (item->flags() | Qt::ItemIsUserCheckable).setFlag(Qt::ItemIsUserCheckable, !ctrl.busy()));
        item->setText(QString("%1   %2    ·    %3")
                          .arg(i + 1, 2, 10, QChar('0'))
                          .arg(trDemo(OperatorRegistry::descriptor(t.typeId).id), trDemo(state)));
        item->setForeground(QColor(state == "Failed"    ? "#c03935"
                                   : state == "Success" ? "#087d64"
                                   : state == "Running" ? "#126ad6"
                                                        : "#37485e"));
    }
}

void MainWindow::display() {
    bool idle = !ctrl.busy(), selected = row() >= 0,
         valid = selected && !ctrl.result(row()).output.empty();
    actions["Result"]->setEnabled(valid);
    if (!valid)
        actions["Result"]->setChecked(false);
    bool output = actions["Result"]->isChecked();
    ImageFrame frame = output ? ctrl.result(row()).output : ctrl.input(row());
    bool editable = idle && selected && !output && !frame.empty();
    view->showFrame(frame, selected ? current().roi : RoiSpec{}, editable);
    actions["ROI"]->setEnabled(editable);
    actions["Clear ROI"]->setEnabled(editable && current().roi.enabled);
    actions["Copy"]->setEnabled(idle && selected);
    actions["Paste"]->setEnabled(idle && ctrl.canPaste());
    actions["Delete"]->setEnabled(idle && selected);
    actions["Move up"]->setEnabled(idle && row() > 0);
    actions["Move down"]->setEnabled(idle && selected && row() + 1 < list->count());
    actions["Clear tasks"]->setEnabled(idle && list->count() > 0);
    for (auto key : QStringList{"Load toolbox", "Save toolbox", "Load workflow", "Save workflow"})
        actions[key]->setEnabled(idle);
    if (auto mask = panel->findChild<QCheckBox*>("checkBoxROI"))
        mask->setEnabled(editable && current().roi.enabled &&
                         OperatorRegistry::descriptor(current().typeId).mask);
    actions["Export"]->setEnabled(idle && valid);
    actions["Run current"]->setEnabled(idle && selected);
    actions["Run all"]->setEnabled(idle);
    actions["Stop"]->setEnabled(ctrl.busy() && !ctrl.cancelling());
    actions["Open image"]->setEnabled(idle);

    tree->setEnabled(idle);
    panel->setEnabled(idle);
    list->setDragEnabled(idle);
    list->setAcceptDrops(idle);
    if (editable && current().roi.enabled)
        guard([&] { current().roi.validate({frame.mat.cols, frame.mat.rows}); });
}

void MainWindow::refresh(int i) {
    {
        QSignalBlocker block(list);
        list->clear();
        for (int j = 0; j < ctrl.list().size(); ++j)
            list->addItem("");
        list->setCurrentRow(qMin(i, list->count() - 1));
    }
    states();
    actions["Result"]->setChecked(false);
    showTask();
    display();
}

void MainWindow::change(QString key, QVariant value) {
    if (row() < 0 || ctrl.busy())
        return;
    auto t = current();
    if (t.params.value(key) == value)
        return;
    t.params[key] = value;
    try {
        t.params = OperatorRegistry::descriptor(t.typeId).params(t.params);
    } catch (QString s) {
        log(trDemo("Error") + "  " + s, "ERROR", 0, row() < 0 ? QUuid() : current().taskId);
        QTimer::singleShot(0, this, [this] { showTask(); });
        return;
    }
    ctrl.editTask(t.taskId, t);
    states();
    display();
}

QString MainWindow::imagePath(bool save) {
    auto filter = QString("*.png *.jpg *.jpeg *.bmp *.tif *.tiff");
    return save ? QFileDialog::getSaveFileName(this, trDemo("Save"), "result.png", filter)
                : QFileDialog::getOpenFileName(this, trDemo("Read"), {}, filter);
}

void MainWindow::showTask() {
    auto old = panel->takeWidget();
    if (old) {
        old->hide();
        old->deleteLater();
    }
    // Parameter widgets are rebuilt from the descriptor of the selected task.
    auto body = new QWidget;
    body->setObjectName("paramContent");
    auto form = new QFormLayout(body);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    panel->setWidget(body);
    if (row() < 0) {
        form->addRow(new QLabel(trDemo("Drag or double-click a tool")));
        return;
    }
    auto t = current();
    auto spec = OperatorRegistry::descriptor(t.typeId);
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
                if (row() >= 0 && current().taskId == t.taskId)
                    change(f.key, line->text().isEmpty() ? QString()
                                                         : QFileInfo(line->text()).absoluteFilePath());
            });
            connect(button, &QPushButton::clicked, this, [=] {
                auto p = imagePath(t.typeId == "save");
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
            if (f.key == "ksize" && t.typeId != "mean")
                spin->setSingleStep(2);
            spin->setValue(v.toDouble());
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [=](double d) {
                if (row() >= 0 && current().taskId == t.taskId)
                    change(f.key, d);
            });
            form->addRow(name, spin);
        }
    }
    auto mask = new QCheckBox(trDemo("Apply only inside ROI"));
    mask->setObjectName("checkBoxROI");
    mask->setChecked(t.roi.mask);
    mask->setEnabled(spec.mask && t.roi.enabled);
    mask->setToolTip(trDemo(spec.mask ? "Draw ROI on input first" : "Mask unavailable"));
    connect(mask, &QCheckBox::clicked, this, [this](bool on) {
        auto t = current();
        t.roi.mask = on;
        ctrl.editTask(t.taskId, t);
        states();
        display();
    });
    form->addRow(mask);
}

void MainWindow::context(QPoint pos) {
    if (ctrl.busy())
        return;
    if (auto clicked = list->itemAt(pos))
        list->setCurrentItem(clicked);
    QMenu menu;
    for (auto k : QStringList{"Copy", "Paste", "Delete"})
        menu.addAction(actions[k]);
    menu.exec(list->viewport()->mapToGlobal(pos));
}

void MainWindow::config(bool tools, bool save) {
    auto name = tools ? "toolbox.json" : "workflow.json";
    auto path = save ? QFileDialog::getSaveFileName(this, trDemo("Save"), name, "JSON (*.json)")
                     : QFileDialog::getOpenFileName(this, trDemo("Open file"), {}, "JSON (*.json)");
    if (path.isEmpty())
        return;
    if (save)
        ConfigStore::save(path, tools ? box : ConfigStore::workflow(ctrl.list(), source));
    else {
        auto obj = ConfigStore::load(path, tools);
        if (tools) {
            box = obj;
            fillTools();
        } else {
            QVector<TaskSpec> tasks;
            for (auto v : obj.value("tasks").toArray())
                tasks << ConfigStore::decodeTask(v.toObject());
            ctrl.replace(tasks, {});
            source = obj.value("sourcePath").toString();
            refresh(0);
            if (!source.isEmpty() &&
                QMessageBox::question(this, trDemo("Open image"), source) == QMessageBox::Yes) {
                ctrl.openSource(source);
                beginRun();
            }
        }
    }
    log(trDemo(save ? "Saved" : "Loaded") + "  " + path);
}

void MainWindow::onRunClicked(int i) {
    ctrl.start(i);
    beginRun();
}

void MainWindow::beginRun() {
    counts.clear();
    elapsed.start();
    states();
    display();
}

void MainWindow::showResult(TaskResult r) {
    states();
    counts[r.state]++;
    log(trDemo(r.state) + "  " + r.message,
        r.state == "Failed"      ? "ERROR"
        : r.state == "Cancelled" ? "WARN"
                                 : "INFO",
        r.runId, r.taskId, r.durationMs);
    if (row() >= 0 && !r.output.empty()) {
        int previous = row() - 1;
        while (previous >= 0 && !ctrl.list()[previous].enabled)
            --previous;
        if (current().taskId == r.taskId || (previous >= 0 && ctrl.list()[previous].taskId == r.taskId))
            display();
    }
}

void MainWindow::retranslateUi() {
    setWindowTitle(trDemo("OpenCV Image Preprocessing") + "  ·  0.3");
    for (auto key : menus.keys())
        menus[key]->setTitle(trDemo(key));
    ui.mainToolBar->setWindowTitle(trDemo("Image processing"));
    logs->setPlaceholderText(trDemo("Ready"));
    for (auto key : actions.keys())
        actions[key]->setText(trDemo(key));
    for (auto key : labels.keys())
        labels[key]->setText(trDemo(key));
    fillTools();
    states();
    showTask();
    display();
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::LanguageChange && actions.contains("Stop"))
        retranslateUi();
}

void MainWindow::language(QString code) {
    ui.actionChinese->setChecked(code == "zh_CN");
    ui.actionEnglish->setChecked(code == "en_US");
    qApp->removeTranslator(&translator);
    if (translator.load(":/" + code + ".qm"))
        qApp->installTranslator(&translator);
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (ctrl.busy()) {
        closing = true;
        ctrl.stop();
        e->ignore();
    } else {
        ctrl.shutdown();
        e->accept();
    }
}

MainWindow::MainWindow() {
    ui.setupUi(this);
    tree = ui.treeWidgetToolBox;
    list = ui.listWidgetTask;
    view = ui.imageView;
    logs = ui.plainTextEditLog;
    panel = ui.scrollAreaParam;
    bar = ui.mainToolBar;
    files = ui.menuFile;
    labels = {{"Toolbox", ui.labelToolBox},
              {"Tasks", ui.labelTask},
              {"Parameters", ui.labelParam},
              {"Activity", ui.labelLog}};
    actions = {{"Open image", ui.actionOpenImage},
               {"Export", ui.actionSaveImage},
               {"Load toolbox", ui.actionLoadToolBox},
               {"Save toolbox", ui.actionSaveToolBox},
               {"Load workflow", ui.actionLoadWorkflow},
               {"Save workflow", ui.actionSaveWorkflow},
               {"Exit", ui.actionExit},
               {"Copy", ui.actionCopyTask},
               {"Paste", ui.actionPasteTask},
               {"Delete", ui.actionDeleteTask},
               {"Move up", ui.actionMoveUp},
               {"Move down", ui.actionMoveDown},
               {"Clear tasks", ui.actionClearTasks},
               {"Run current", ui.actionRunCurrent},
               {"Run all", ui.actionRunAll},
               {"Stop", ui.actionStop},
               {"Input", ui.actionShowInput},
               {"Result", ui.actionShowResult},
               {"Zoom in", ui.actionZoomIn},
               {"Zoom out", ui.actionZoomOut},
               {"Original size", ui.actionOriginalSize},
               {"Fit", ui.actionFitWindow},
               {"ROI", ui.actionDrawROI},
               {"Clear ROI", ui.actionClearROI},
               {"简体中文", ui.actionChinese},
               {"English", ui.actionEnglish},
               {"Instructions", ui.actionHelp},
               {"About", ui.actionAbout}};
    menus = {{"File", ui.menuFile}, {"Edit", ui.menuEdit},         {"Run", ui.menuRun},
             {"View", ui.menuView}, {"Language", ui.menuLanguage}, {"Help", ui.menuHelp}};
    ui.splitterWork->setSizes({200, 740, 340});
    ui.splitterMain->setSizes({660, 125});
    ui.splitterRight->setSizes({300, 360});

    list->resolveTool = [this](QString id, int hint) {
        auto tools = box.value("tools").toArray();
        for (int i = 0; i < tools.size(); ++i) {
            auto obj = tools.at(i).toObject();
            if ((hint < 0 || i == hint) && obj.value("enabled").toBool() &&
                obj.value("typeId").toString() == id)
                return i;
        }
        log(trDemo("Invalid drop"), "WARN");
        return -1;
    };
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
        showTask();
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
    connect(view, &ImageView::status, this, [this](QString s) { statusBar()->showMessage(s); });
    connect(view, &ImageView::rejected, this,
            [this](QString msg) { log(msg, "WARN", 0, current().taskId); });
    auto editRoi = [this](RoiSpec roi) {
        if (row() < 0 || ctrl.busy())
            return;
        auto t = current();
        t.roi = roi;
        ctrl.editTask(t.taskId, t);
        states();
        showTask();
        display();
    };
    connect(view, &ImageView::edited, this, editRoi);
    action("Load toolbox", [this] { config(true, false); }, files);
    action("Save toolbox", [this] { config(true, true); }, files);
    action("Load workflow", [this] { config(false, false); }, files);
    action("Save workflow", [this] { config(false, true); }, files);
    auto langs = new QActionGroup(this);
    langs->addAction(ui.actionChinese);
    langs->addAction(ui.actionEnglish);
    action("简体中文", [this] { language("zh_CN"); });
    action("English", [this] { language("en_US"); });
    action("Exit", [this] { close(); });
    action("Copy", [this] {
        ctrl.copy(row());
        actions["Paste"]->setEnabled(ctrl.canPaste());
    });
    action("Paste", [this] {
        int i = row() + 1;
        ctrl.paste(i);
        refresh(i);
    });
    action("Delete", [this] {
        int i = row();
        ctrl.remove(i);
        refresh(i);
    });
    action("Move up", [this] {
        int i = row();
        ctrl.move(i, i - 1);
        refresh(i - 1);
    });
    action("Move down", [this] {
        int i = row();
        ctrl.move(i, i + 1);
        refresh(i + 1);
    });
    action("Clear tasks", [this] {
        if (QMessageBox::question(this, trDemo("Clear tasks"), trDemo("Clear all tasks?")) ==
            QMessageBox::Yes) {
            ctrl.replace({}, ctrl.input(-1));
            refresh(-1);
            log(trDemo("Tasks cleared"));
        }
    });
    action("Input", [this] {
        actions["Result"]->setChecked(false);
        display();
    });
    action("Zoom in", [this] { view->zoomBy(1.2); });
    action("Zoom out", [this] { view->zoomBy(1 / 1.2); });
    action("Original size", [this] { view->zoomBy(1 / view->transform().m11()); });
    action("Instructions", [this] {
        QMessageBox::information(this, trDemo("Instructions"),
                                 trDemo("Use the wheel to zoom. Drag on the input to draw an ROI. "
                                        "Press F5 to run all tasks."));
    });
    action("About", [this] {
        QMessageBox::about(this, trDemo("About"),
                           trDemo("OpenCV Image Preprocessing") + " 0.3.0.0\nQt " + qVersion() +
                               " / OpenCV " + CV_VERSION);
    });
    bar->setMovable(false);
    action("Open image", [this] {
        auto path = imagePath(false);
        if (path.isEmpty())
            return;
        ctrl.openSource(path);
        beginRun();
    });
    action("Export", [this] {
        auto p = imagePath(true);
        if (!p.isEmpty()) {
            ctrl.exportResult(p, row());
            beginRun();
        }
    });

    action("Run current", [this] { onRunClicked(row()); });
    auto all = action("Run all", [this] { onRunClicked(-1); });
    all->setShortcut(Qt::Key_F5);
    bar->widgetForAction(all)->setObjectName("primary");
    action("Stop", [this] {
        ctrl.stop();
        display();
        log(trDemo("Cancelling"), "WARN", ctrl.currentRunId());
    });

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
    roiMenu->addAction(action("Clear ROI", [editRoi] { editRoi({}); }));
    connect(&ctrl, &TaskController::fileResult, this, [this](RunMode mode, QString path, TaskResult r) {
        if (r.state == "Success" && mode == RunMode::OpenSource) {
            source = path;
            actions["Result"]->setChecked(false);
        }
        counts[r.state]++;
        log(trDemo(r.state) + "  " + path + "  " + r.message,
            r.state == "Failed"      ? "ERROR"
            : r.state == "Cancelled" ? "WARN"
                                     : "INFO",
            r.runId, r.taskId, r.durationMs);
    });
    connect(&ctrl, &TaskController::changed, this, &MainWindow::showResult);
    connect(&ctrl, &TaskController::done, this, [this](int run) {
        log(QString("#%1   %2 %3   %4 %5   %6 %7   ·   %8 ms")
                .arg(run)
                .arg(trDemo("Success"))
                .arg(counts["Success"])
                .arg(trDemo("Failed"))
                .arg(counts["Failed"])
                .arg(trDemo("Cancelled"))
                .arg(counts["Cancelled"])
                .arg(elapsed.elapsed()),
            counts["Failed"]      ? "ERROR"
            : counts["Cancelled"] ? "WARN"
                                  : "INFO",
            run, {}, elapsed.elapsed());
        states();
        if ((ctrl.activeMode() == RunMode::All || ctrl.activeMode() == RunMode::Current) && row() >= 0 &&
            !ctrl.result(row()).output.empty())
            actions["Result"]->setChecked(true);
        display();
        if (closing)
            close();
    });
    language("zh_CN");
    retranslateUi();
}
