#include "controller.h"
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TaskController c;
    TaskSpec t;
    t.typeId = "linear";
    t.params = {{"beta", 5}};
    c.replace({t}, {cv::Mat::zeros(4, 4, CV_8UC1), PixelFormat::Gray});
    QObject::connect(&c, &TaskController::done, &app, [&] {
        auto r = c.result(0);
        qInfo() << r.state << r.message;
        app.exit(!r.output.empty() && r.output.mat.at<uchar>(0, 0) == 5 ? 0 : 1);
    });
    QTimer::singleShot(5000, &app, [] { QCoreApplication::exit(2); });
    c.start();
    return app.exec();
}
