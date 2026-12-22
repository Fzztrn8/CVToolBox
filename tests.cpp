#include "mainwindow.h"
#include <QtTest>
#include <opencv2/imgproc.hpp>
class DemoTests : public QObject {
    Q_OBJECT
    ImageFrame color, gray;
    QTemporaryDir dir;
    TaskSpec task(QString id, QVariantMap p = {}) {
        TaskSpec t;
        t.typeId = id;
        t.params = OperatorRegistry::descriptor(id).params(p);
        return t;
    }
    ImageFrame process(QString id, ImageFrame f, QVariantMap p = {}, RoiSpec roi = {}) {
        std::unique_ptr<IOperator, decltype(&destroyOperator)> op(createOperator(id.toUtf8()),
                                                                  destroyOperator);
        TaskSpec t = task(id, p);
        t.roi = roi;
        return executeTask(*op, f, t);
    }
  private slots:
    void initTestCase() {
        color.mat.create(100, 160, CV_8UC3);
        cv::RNG rng(42);
        rng.fill(color.mat, cv::RNG::UNIFORM, 0, 256);
        gray.format = PixelFormat::Gray;
        cv::cvtColor(color.mat, gray.mat, cv::COLOR_BGR2GRAY);
    }
    void registryContract() {
        QSet<QString> types;
        for (const auto& descriptor : OperatorRegistry::descriptors()) {
            auto id = descriptor.id.toLower();
            QVERIFY(!types.contains(id));
            types.insert(id);
            auto a = OperatorRegistry::create(id), b = OperatorRegistry::create(id);
            QVERIFY(a && b && a.get() != b.get());
            QCOMPARE(a->supportsRoi(), descriptor.mask);
            QString error;
            QVERIFY(a->validate(descriptor.params(), error));
            QVERIFY(!a->validate({{"unknown", true}}, error));
            QVERIFY(!error.isEmpty());
            ImageFrame output = color;
            QVERIFY(!a->execute({}, output, {{"unknown", true}}, error));
            QVERIFY(output.empty());
        }
        QCOMPARE(types.size(), 15);
        QVERIFY(!createOperator("nonexistent"));
        auto op = OperatorRegistry::create("gaussian");
        QString err;
        QVERIFY(!op->validate({{"ksize", "3"}}, err));
        QVERIFY(!op->validate({{"ksize", 0}, {"sigmaX", 0}}, err));
        QVERIFY(op->validate({{"ksize", 0}, {"sigmaX", 1.0}}, err));
        QVERIFY(!OperatorRegistry::create("morphology")->validate({{"iterations", 0}}, err));
        QVERIFY(!OperatorRegistry::create("threshold")->validate({{"threshold", 256}}, err));
    }
    void controllerContract() {
        TaskController ctrl;
        auto first = task("gaussian"), second = task("mean");
        ctrl.replace({first, second}, color);
        QSignalSpy requests(&ctrl, &TaskController::submit);
        ctrl.run(RunMode::Current, first.taskId);
        QCOMPARE(requests.count(), 1);
        auto request = qvariant_cast<ExecutionRequest>(requests.first().first());
        QVERIFY(request.mode == RunMode::Current);
        QCOMPARE(request.tasks.size(), 1);
        QVERIFY(request.input.mat.data != color.mat.data);
        QVERIFY(ctrl.state() == RunState::Running);
        ctrl.remove(1);
        ctrl.move(0, 1);
        ctrl.replace({}, {});
        QCOMPARE(ctrl.list().size(), 2);
        QTRY_VERIFY(!ctrl.busy());
        QVERIFY(!ctrl.result(0).output.empty());
        ctrl.copy(0);
        ctrl.paste(1);
        QVERIFY(ctrl.list()[0].taskId != ctrl.list()[1].taskId);
        auto edit = ctrl.list()[1];
        edit.params["ksize"] = 9;
        ctrl.editTask(edit.taskId, edit);
        QCOMPARE(ctrl.list()[0].params.value("ksize").toInt(), 5);
        QVERIFY(!ctrl.result(0).output.empty());
        ctrl.remove(1);
        first.enabled = false;
        ctrl.replace({first}, color);
        QVERIFY_EXCEPTION_THROWN(ctrl.start(), QString);
        QVERIFY_EXCEPTION_THROWN(ctrl.start(0), QString);
        QCOMPARE(requests.count(), 1);
        QVERIFY_EXCEPTION_THROWN(ctrl.replace({first, first}, {}), QString);
        QCOMPARE(ctrl.list().size(), 1);
        QVERIFY(!ctrl.input(-1).empty());
    }
    void fileActions() {
        TaskController c;
        auto path = dir.filePath("原图与导出.png");
        saveImage(path, color);
        c.replace({task("grayscale")}, {});
        c.openSource(path);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(cv::norm(c.input(0).mat, color.mat, cv::NORM_INF), 0.);
        c.start();
        QTRY_VERIFY(!c.busy());
        auto previous = c.result(0).runId;
        c.exportResult(path, 0);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(cv::norm(readImage(path, "Auto").mat, gray.mat, cv::NORM_INF), 0.);
        QCOMPARE(c.result(0).runId, previous);
        c.openSource(dir.filePath("missing.png"));
        QTRY_VERIFY(!c.busy());
        QCOMPARE(c.result(0).runId, previous);
        c.openSource(path);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.result(0).output.empty());
        for (auto id : QStringList{"read", "save"}) {
            c.replace({task(id, {{"path", dir.filePath("missing/subdir/x.png")}}), task("mean")}, color);
            c.start();
            QTRY_VERIFY(!c.busy());
            QCOMPARE(c.result(0).state, QString("Failed"));
            QVERIFY(!c.result(0).message.isEmpty());
            QVERIFY(c.result(1).output.empty());
        }
    }
    void documentExamples() {
        auto f = dir.filePath("workflow.json");
        auto spec = task("gaussian");
        spec.roi = RoiSpec::fromJson({{"enabled", true},
                                      {"shapeType", "rect"},
                                      {"x", 20},
                                      {"y", 30},
                                      {"width", 100},
                                      {"height", 80}});
        auto workflow = ConfigStore::workflow({spec}, "images/input.png");
        QVERIFY(!spec.roi.toJson().contains("mask"));
        ConfigStore::save(f, workflow);
        auto loaded = ConfigStore::load(f, false);
        QCOMPARE(loaded.value("sourcePath").toString(), dir.filePath("images/input.png"));
        auto toolConfig = ConfigStore::load(QFINDTESTDATA("examples/toolbox.json"), true);
        QCOMPARE(toolConfig["tools"].toArray().size(), 5);
        ConfigStore::save(f, toolConfig);
        QCOMPARE(ConfigStore::load(f, true), toolConfig);
        auto broken = workflow;
        broken["unexpected"] = 0;
        ConfigStore::save(f, broken);
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(f, false), QString);
        spec.roi.mask = true;
        spec.typeId = "save";
        spec.params.clear();
        ConfigStore::save(f, ConfigStore::workflow({spec}, ""));
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(f, false), QString);
        QVERIFY_EXCEPTION_THROWN(
            RoiSpec::fromJson(
                {{"enabled", true}, {"shapeType", "circle"}, {"cx", 2}, {"cy", 2}, {"radius", -1}}),
            QString);
    }
    void menuAndLogging() {
        MainWindow w;
        w.show();
        QTest::qWait(20);
        QCOMPARE(w.menuBar()->actions().size(), 6);
        QVERIFY(!w.actions["ROI"]->isEnabled());
        QVERIFY(!w.actions["Export"]->isEnabled());
        w.addTool(9, 0);
        w.actions["Copy"]->trigger();
        w.actions["Paste"]->trigger();
        QCOMPARE(w.ctrl.list().size(), 2);
        QVERIFY(w.ctrl.list()[0].taskId != w.ctrl.list()[1].taskId);
        w.actions["Delete"]->trigger();
        QCOMPARE(w.ctrl.list().size(), 1);
        w.ctrl.replace(w.ctrl.list(), gray);
        w.refresh(0);
        w.actions["Run all"]->trigger();
        QVERIFY(!w.actions["Paste"]->isEnabled());
        QVERIFY(!w.actions["Run current"]->isEnabled());
        QVERIFY(w.actions["Stop"]->isEnabled());
        QTRY_VERIFY(!w.ctrl.busy());
        auto log = w.logs->toPlainText();
        QVERIFY(log.contains(w.current().taskId.toString()));
        for (auto line : log.split('\n')) {
            QVERIFY(line.contains("runId="));
            QVERIFY(line.contains("taskId="));
            QVERIFY(line.contains("durationMs="));
            QVERIFY(line.contains("[INFO]"));
        }
        QVERIFY(w.actions["Export"]->isEnabled());
        w.actions["Input"]->trigger();
        QVERIFY(w.actions["ROI"]->isEnabled());
        w.change("ksize", 4);
        QCOMPARE(w.current().params.value("ksize").toInt(), 5);
        QVERIFY(w.logs->toPlainText().contains("[ERROR]"));
    }
    void cancellationBoundary() {
        auto first = task("mean"), last = task("save", {{"path", dir.filePath("skip.png")}});
        auto token = std::make_shared<std::atomic<bool>>(false);
        TaskWorker worker;
        QVector<TaskResult> results;
        connect(&worker, &TaskWorker::resultReady, [&](TaskResult r) {
            results << r;
            if (r.state == "Success")
                token->store(true);
        });
        QSignalSpy done(&worker, &TaskWorker::runFinished);
        worker.execute({17, RunMode::All, {first, last}, color, token});
        QCOMPARE(done.count(), 1);
        QCOMPARE(results.size(), 3);
        QCOMPARE(results[1].state, QString("Success"));
        QCOMPARE(results[2].state, QString("Cancelled"));
        QVERIFY(!QFile::exists(dir.filePath("skip.png")));
    }
    void pixels() {
        cv::Mat ref;
        auto eq = [&](QString id, QVariantMap p = QVariantMap{}) {
            QCOMPARE(cv::norm(process(id, gray, p).mat, ref, cv::NORM_INF), 0.);
        };
        QCOMPARE(cv::norm(process("grayscale", color).mat, gray.mat, cv::NORM_INF), 0.);
        cv::blur(gray.mat, ref, {3, 3});
        eq("mean");
        cv::GaussianBlur(gray.mat, ref, {5, 5}, 1);
        eq("gaussian");
        cv::medianBlur(gray.mat, ref, 3);
        eq("median");
        cv::threshold(gray.mat, ref, 127, 255, 0);
        eq("threshold");
        cv::threshold(gray.mat, ref, 0, 255, cv::THRESH_OTSU);
        eq("otsu");
        cv::equalizeHist(gray.mat, ref);
        eq("equalize");
        cv::Canny(gray.mat, ref, 50, 150);
        eq("canny");
        cv::Mat signedImage;
        cv::Sobel(gray.mat, signedImage, CV_16S, 1, 0);
        cv::convertScaleAbs(signedImage, ref);
        eq("sobel");
        cv::Laplacian(gray.mat, signedImage, CV_16S);
        cv::convertScaleAbs(signedImage, ref);
        eq("laplacian");
        gray.mat.convertTo(ref, -1, 2, 10);
        eq("linear", {{"alpha", 2}, {"beta", 10}});
        int i = 0;
        for (auto s : QStringList{"Erode", "Dilate", "Open", "Close", "Gradient"}) {
            cv::morphologyEx(gray.mat, ref, i++, cv::Mat::ones(3, 3, CV_8U));
            eq("morphology", {{"operation", s}});
        }
        for (auto s : QStringList{"RGB", "HSV"}) {
            auto f = process("color", color, {{"target", s}});
            cv::cvtColor(color.mat, ref, s == "RGB" ? cv::COLOR_BGR2RGB : cv::COLOR_BGR2HSV);
            QCOMPARE(cv::norm(f.mat, ref, cv::NORM_INF), 0.);
            cv::Mat bgr;
            cv::cvtColor(ref, bgr, s == "RGB" ? cv::COLOR_RGB2BGR : cv::COLOR_HSV2BGR);
            QCOMPARE(cv::norm(process("color", f, {{"target", "BGR"}}).mat, bgr, cv::NORM_INF), 0.);
        }
        QVERIFY_EXCEPTION_THROWN(process("median", gray, {{"ksize", 4}}), QString);
        QVERIFY_EXCEPTION_THROWN(process("canny", color), QString);
        QVERIFY_EXCEPTION_THROWN(process("canny", gray, {{"low", 160}}), QString);
    }
    void config() {
        auto path = dir.filePath("配置.json");
        ConfigStore::save(path, ConfigStore::defaultBox());
        QVERIFY(ConfigStore::load(path, true) == ConfigStore::defaultBox());
        auto t = task("gaussian");
        t.roi = RoiSpec::fromJson({{"enabled", true},
                                   {"shapeType", "rect"},
                                   {"x", 2},
                                   {"y", 3},
                                   {"width", 8},
                                   {"height", 12}});
        auto w = ConfigStore::workflow({t}, "");
        ConfigStore::save(path, w);
        QVERIFY(ConfigStore::load(path, false) == w);
        ConfigStore::save(path, ConfigStore::workflow({t, t}, ""));
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(path, false), QString);
        t.typeId = "missing";
        ConfigStore::save(path, ConfigStore::workflow({t}, ""));
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(path, false), QString);
        ConfigStore::save(path, {});
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(path, false), QString);
        w["schemaVersion"] = 2;
        ConfigStore::save(path, w);
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(path, false), QString);
        w["schemaVersion"] = 1;
        auto first = w.value("tasks").toArray().first().toObject();
        first.remove("params");
        w["tasks"] = QJsonArray{first};
        ConfigStore::save(path, w);
        auto restored = ConfigStore::decodeTask(
            ConfigStore::load(path, false).value("tasks").toArray().first().toObject());
        QCOMPARE(restored.params.value("ksize").toInt(), 5);
        QFile broken(path);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{");
        broken.close();
        QVERIFY_EXCEPTION_THROWN(ConfigStore::load(path, false), QString);
    }
    void workflowTest() {
        auto in = dir.filePath("原图.png"), out = dir.filePath("结果.png");
        saveImage(in, color);
        TaskController ctrl;
        ctrl.replace({task("read", {{"path", in}}), task("grayscale"), task("gaussian"), task("otsu"),
                      task("save", {{"path", out}})},
                     {});
        QVERIFY_EXCEPTION_THROWN(ctrl.start(2), QString);
        ctrl.start();
        QVERIFY_EXCEPTION_THROWN(ctrl.start(), QString);
        QTRY_VERIFY(!ctrl.busy());
        QCOMPARE(ctrl.result(4).state, QString("Success"));
        cv::Mat ref;
        cv::GaussianBlur(gray.mat, ref, {5, 5}, 1);
        cv::threshold(ref, ref, 0, 255, cv::THRESH_OTSU);
        QCOMPARE(cv::norm(readImage(out, "Gray").mat, ref, cv::NORM_INF), 0.);
        ctrl.start(2);
        QTRY_VERIFY(!ctrl.busy());
        QVERIFY(ctrl.result(3).output.empty());
        ctrl.add(3, ctrl.list()[2]);
        QVERIFY(ctrl.list()[2].taskId != ctrl.list()[3].taskId);
        ctrl.move(2, 3);
        QVERIFY(ctrl.result(2).output.empty());
        QVERIFY(!ctrl.result(1).output.empty());
        ctrl.remove(3);
        auto t = ctrl.list()[1];
        t.enabled = false;
        ctrl.edit(1, t);
        ctrl.start();
        QTRY_VERIFY(!ctrl.busy());
        QCOMPARE(ctrl.result(1).state, QString("Skipped"));
        QCOMPARE(ctrl.result(3).state, QString("Failed"));
        QVERIFY(ctrl.result(4).output.empty());
    }
    void threadedUi() {
        MainWindow w;
        w.show();
        QTest::qWait(30);
        auto large = ImageFrame(cv::Mat::zeros(1024, 1536, CV_8UC1), PixelFormat::Gray);
        QVector<TaskSpec> tasks;
        for (int i = 0; i < 12; ++i)
            tasks << task("gaussian", {{"ksize", 31}});
        tasks << task("save", {{"path", dir.filePath("after-stop.png")}});
        w.ctrl.replace(tasks, large);
        w.refresh(0);
        bool handled = false;
        connect(&w.ctrl, &TaskController::changed, &w, [&](TaskResult res) {
            if (res.state != "Running" || handled)
                return;
            handled = true;
            auto z = w.view->transform().m11();
            w.actions["Zoom in"]->trigger();
            QVERIFY(w.view->transform().m11() > z);
            QVERIFY(!w.actions["Run all"]->isEnabled());
            w.actions["Stop"]->trigger();
            QVERIFY(w.ctrl.state() == RunState::Cancelling);
        });
        w.onRunClicked(-1);
        QTRY_VERIFY(!w.ctrl.busy());
        QVERIFY(handled);
        QVERIFY(!QFile::exists(dir.filePath("after-stop.png")));
        QCOMPARE(w.ctrl.result(tasks.size() - 1).state, QString("Cancelled"));
        QVERIFY(w.actions["Run all"]->isEnabled());
    }
    void roiInputAndMasks() {
        auto t = task("linear", {{"alpha", 0}, {"beta", 255}});
        t.roi = RoiSpec::fromJson({{"enabled", true},
                                   {"shapeType", "rect"},
                                   {"x", 10},
                                   {"y", 20},
                                   {"width", 40},
                                   {"height", 30}});
        auto base = gray.mat.clone();
        cv::Mat full(gray.mat.size(), CV_8UC1, cv::Scalar(255));
        QCOMPARE(cv::norm(process("linear", gray, t.params, t.roi).mat, full, cv::NORM_INF), 0.);
        t.roi.mask = true;
        cv::Mat expected = gray.mat.clone();
        cv::rectangle(expected, cv::Point(10, 20), cv::Point(50, 50), 255, -1);
        auto out = process("linear", gray, t.params, t.roi);
        QCOMPARE(cv::norm(out.mat, expected, cv::NORM_INF), 0.);
        QCOMPARE(cv::norm(gray.mat, base, cv::NORM_INF), 0.);
        QVERIFY_EXCEPTION_THROWN(process("grayscale", color, {}, t.roi), QString);
        TaskController ctrl;
        ctrl.replace({t, task("mean")}, gray);
        ctrl.start();
        QTRY_VERIFY(!ctrl.busy());
        QVERIFY(!ctrl.result(1).output.empty());
        ctrl.replace(ctrl.list(), {cv::Mat::zeros(5, 5, CV_8UC1), PixelFormat::Gray});
        ctrl.start();
        QTRY_VERIFY(!ctrl.busy());
        QCOMPARE(ctrl.result(0).state, QString("Failed"));
        QVERIFY(ctrl.result(1).output.empty());
    }
    void stop() {
        TaskController c;
        QVector<TaskSpec> tasks(100, task("gaussian"));
        for (auto& t : tasks)
            t.taskId = QUuid::createUuid();
        c.replace(tasks, color);
        c.start();
        c.stop();
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.result(99).output.empty());
    }
    void dragTest() {
        MainWindow w;
        w.show();
        QTest::qWait(30);
        auto target = w.list->viewport();
        auto drop = [&](int index) {
            QMimeData mime;
            mime.setData(
                "application/x-tool",
                w.box.value("tools").toArray().at(index).toObject().value("typeId").toString().toUtf8());
            QPoint point(5, 90);
            QDragEnterEvent enter(point, Qt::CopyAction, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(target, &enter);
            QVERIFY(enter.isAccepted());
            QDropEvent event(point, Qt::CopyAction, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(target, &event);
            QVERIFY(event.isAccepted());
        };
        drop(9);
        drop(9);
        drop(2);
        QCOMPARE(w.ctrl.list().size(), 3);
        QVERIFY(w.ctrl.list()[0].taskId != w.ctrl.list()[1].taskId);
        w.list->dropped(2, 0, true);
        QCOMPARE(w.ctrl.list()[0].typeId, QString("grayscale"));
    }
    void interfaceTest() {
        MainWindow w;
        w.show();
        QTest::qWait(30);
        w.addTool(2, 0);
        w.addTool(9, 1);
        w.addTool(9, 2);
        w.change("ksize", 7);
        QCOMPARE(w.ctrl.list().at(1).params.value("ksize").toInt(), 5);
        w.ctrl.replace(w.ctrl.list(), color);
        w.onRunClicked(-1);
        QTRY_VERIFY(!w.ctrl.busy());
        QVERIFY(!w.ctrl.result(2).output.empty());
        auto data = ConfigStore::workflow(w.ctrl.list(), "");
        w.language("en_US");
        QTRY_COMPARE(w.actions["Stop"]->text(), QString("Stop"));
        w.language("zh_CN");
        QTRY_COMPARE(w.actions["Stop"]->text(), QString("停止"));
        QVERIFY(data == ConfigStore::workflow(w.ctrl.list(), ""));
        w.resize(1100, 750);
        QTest::qWait(20);
        w.view->fit();
        if (qEnvironmentVariableIsSet("DEMO_SCREEN")) {
            auto config = ConfigStore::load(QFINDTESTDATA("examples/workflow.json"), false);
            QVector<TaskSpec> demo;
            for (auto obj : config.value("tasks").toArray())
                demo << ConfigStore::decodeTask(obj.toObject());
            demo.last().params["path"] = dir.filePath("demo.png");
            w.ctrl.replace(demo, {});
            w.refresh(2);
            w.onRunClicked(-1);
            QTRY_VERIFY(!w.ctrl.busy());
            w.actions["Result"]->setChecked(false);
            w.display();
            w.view->fit();
            QTest::qWait(30);
            w.grab().save(qgetenv("DEMO_SCREEN"));
        }
        w.onRunClicked(-1);
        w.close();
        QTRY_VERIFY(!w.isVisible());
    }
    void shapes() {
        ImageView v;
        v.resize(640, 480);
        v.show();
        QTest::qWait(20);
        RoiSpec r;
        connect(&v, &ImageView::edited, [&](RoiSpec obj) { r = obj; });
        auto pos = [&](int x, int y) { return v.mapFromScene(x, y); };
        auto drag = [&](QPoint a, QPoint b) {
            QTest::mousePress(v.viewport(), Qt::LeftButton, {}, a);
            QMouseEvent e(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent(v.viewport(), &e);
            QTest::mouseRelease(v.viewport(), Qt::LeftButton, {}, b);
        };
        for (QString s : QStringList{"rect", "rotated", "ellipse", "circle", "polygon"}) {
            v.showFrame(gray, {}, true);
            v.begin(s);
            if (s == "polygon") {
                for (auto p : {pos(30, 30), pos(55, 30), pos(55, 55)})
                    QTest::mouseClick(v.viewport(), Qt::LeftButton, {}, p);
                QTest::mouseDClick(v.viewport(), Qt::LeftButton, {}, pos(30, 55));
            } else
                drag(pos(35, 35), pos(50, 50));
            QCOMPARE(r.shapeType, s);
            auto old = r;
            auto saved = RoiSpec::fromJson(r.toJson());
            QCOMPARE(saved.toJson(), r.toJson());
            v.zoomBy(1.2);
            v.fit();
            auto items = v.scene()->items();
            auto region = dynamic_cast<RoiItem*>(items.first());
            QVERIFY(region);
            QVERIFY(region->boundingRect().contains(region->shape().boundingRect()));
            QCOMPARE(region->dataSpec().toJson(), old.toJson());
            drag(pos(40, 40), pos(42, 42));
            QVERIFY(old.toJson() != r.toJson());
            old = r;
            auto bounds = r.path().boundingRect();
            auto grip = bounds.bottomRight();
            if (s == "circle" || s == "ellipse")
                grip.setY(bounds.center().y());
            if (s == "polygon")
                grip += QPointF(14, 14) / v.transform().m11();
            drag(v.mapFromScene(grip), v.mapFromScene(grip + QPointF(4, 4)));
            QVERIFY(old.toJson() != r.toJson());
            if (s == "rotated") {
                auto b = r.path().boundingRect();
                auto rot = v.mapFromScene(QPointF(b.center().x(), b.top())) - QPoint(0, 22);
                drag(rot, rot + QPoint(12, 0));
                QVERIFY(r.angleDeg != 0);
            }
            r.mask = true;
            auto f = process("linear", gray, {{"alpha", 0}, {"beta", 255}}, r);
            QCOMPARE(f.mat.at<uchar>(42, 42), uchar(255));
            QCOMPARE(f.mat.at<uchar>(0, 0), gray.mat.at<uchar>(0, 0));
            QVERIFY_EXCEPTION_THROWN(r.validate({10, 10}), QString);
        }
    }
};
QTEST_MAIN(DemoTests)
#include "tests.moc"
