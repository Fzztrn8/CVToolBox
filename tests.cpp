#include "mainwindow.h"
#include <QtTest>
#include <opencv2/imgproc.hpp>
class DemoTests : public QObject {
    Q_OBJECT
    Frame color, gray;
    QTemporaryDir dir;
    Task task(QString id, Json p = {}) {
        Task t;
        t.type = id;
        t.params = tool(id).params(p);
        return t;
    }
    Frame process(QString id, Frame f, Json p = {}, Json roi = {}) {
        std::unique_ptr<IOperator, decltype(&destroyOperator)> op(createOperator(id.toUtf8()),
                                                                  destroyOperator);
        return op->execute(f, p, roi);
    }
  private slots:
    void initTestCase() {
        color.mat.create(100, 160, CV_8UC3);
        cv::RNG rng(42);
        rng.fill(color.mat, cv::RNG::UNIFORM, 0, 256);
        gray.format = Format::Gray;
        cv::cvtColor(color.mat, gray.mat, cv::COLOR_BGR2GRAY);
    }
    void pixels() {
        cv::Mat ref;
        auto eq = [&](QString id, Json p = Json{}) {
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
        saveConfig(path, defaultBox());
        QVERIFY(loadConfig(path, true) == defaultBox());
        auto t = task("gaussian");
        t.roi = {{"enabled", true}, {"shapeType", "rect"}, {"x", 2},
                 {"y", 3},          {"width", 8},          {"height", 12}};
        auto w = workflow({t}, "");
        saveConfig(path, w);
        QVERIFY(loadConfig(path, false) == w);
        saveConfig(path, workflow({t, t}, ""));
        QVERIFY_EXCEPTION_THROWN(loadConfig(path, false), QString);
        t.type = "missing";
        saveConfig(path, workflow({t}, ""));
        QVERIFY_EXCEPTION_THROWN(loadConfig(path, false), QString);
        saveConfig(path, {});
        QVERIFY_EXCEPTION_THROWN(loadConfig(path, false), QString);
        w["schemaVersion"] = 2;
        saveConfig(path, w);
        QVERIFY_EXCEPTION_THROWN(loadConfig(path, false), QString);
        w["schemaVersion"] = 1;
        auto first = w.value("tasks").toArray().first().toObject();
        first.remove("params");
        w["tasks"] = QJsonArray{first};
        saveConfig(path, w);
        auto restored = decodeTask(loadConfig(path, false).value("tasks").toArray().first().toObject());
        QCOMPARE(restored.params.value("ksize").toInt(), 5);
        QFile broken(path);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{");
        broken.close();
        QVERIFY_EXCEPTION_THROWN(loadConfig(path, false), QString);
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
        ctrl.insert(3, ctrl.list()[2]);
        QVERIFY(ctrl.list()[2].id != ctrl.list()[3].id);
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
    void stop() {
        TaskController c;
        QVector<Task> tasks(100, task("gaussian"));
        for (auto& t : tasks)
            t.id = QUuid::createUuid();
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
            mime.setData("application/x-tool", QByteArray::number(index));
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
        QVERIFY(w.ctrl.list()[0].id != w.ctrl.list()[1].id);
        w.list->dropped(2, 0, true);
        QCOMPARE(w.ctrl.list()[0].type, QString("grayscale"));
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
        w.run(-1);
        QTRY_VERIFY(!w.ctrl.busy());
        QVERIFY(!w.ctrl.result(2).output.empty());
        auto data = workflow(w.ctrl.list(), "");
        w.language("en_US");
        QTRY_COMPARE(w.actions["Stop"]->text(), QString("Stop"));
        w.language("zh_CN");
        QTRY_COMPARE(w.actions["Stop"]->text(), QString("停止"));
        QVERIFY(data == workflow(w.ctrl.list(), ""));
        w.resize(1100, 750);
        QTest::qWait(20);
        w.view->fit();
        if (qEnvironmentVariableIsSet("DEMO_SCREEN")) {
            auto config = loadConfig(QFINDTESTDATA("examples/workflow.json"), false);
            QVector<Task> demo;
            for (auto obj : config.value("tasks").toArray())
                demo << decodeTask(obj.toObject());
            demo.last().params["path"] = dir.filePath("demo.png");
            w.ctrl.replace(demo, {});
            w.refresh(2);
            w.run(-1);
            QTRY_VERIFY(!w.ctrl.busy());
            w.actions["Result"]->setChecked(false);
            w.display();
            w.view->fit();
            QTest::qWait(30);
            w.grab().save(qgetenv("DEMO_SCREEN"));
        }
        w.run(-1);
        w.close();
        QTRY_VERIFY(!w.isVisible());
    }
    void shapes() {
        View v;
        v.resize(640, 480);
        v.show();
        QTest::qWait(20);
        Json r;
        connect(&v, &View::edited, [&](Json obj) { r = obj; });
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
            QCOMPARE(r.value("shapeType").toString(), s);
            auto old = r;
            drag(pos(40, 40), pos(42, 42));
            QVERIFY(old != r);
            old = r;
            auto bounds = geometry(r).boundingRect();
            auto grip = bounds.bottomRight();
            if (s == "circle" || s == "ellipse")
                grip.setY(bounds.center().y());
            if (s == "polygon")
                grip += QPointF(14, 14) / v.transform().m11();
            drag(v.mapFromScene(grip), v.mapFromScene(grip + QPointF(4, 4)));
            QVERIFY(old != r);
            if (s == "rotated") {
                auto b = geometry(r).boundingRect();
                auto rot = v.mapFromScene(QPointF(b.center().x(), b.top())) - QPoint(0, 22);
                drag(rot, rot + QPoint(12, 0));
                QVERIFY(r.value("angleDeg").toDouble() != 0);
            }
            r["mask"] = true;
            auto f = process("linear", gray, {{"alpha", 0}, {"beta", 255}}, r);
            QCOMPARE(f.mat.at<uchar>(42, 42), uchar(255));
            QCOMPARE(f.mat.at<uchar>(0, 0), gray.mat.at<uchar>(0, 0));
            QVERIFY_EXCEPTION_THROWN(checkRoi(r, {10, 10}), QString);
        }
    }
};
QTEST_MAIN(DemoTests)
#include "tests.moc"
