#include "core.h"
#include <opencv2/imgproc.hpp>
static cv::Mat makeMask(const RoiSpec& r, cv::Size size) {
    cv::Mat mask = cv::Mat::zeros(size, CV_8UC1);
    cv::Point c(qRound(r.cx), qRound(r.cy));
    if (r.shapeType == "circle")
        cv::circle(mask, c, qRound(r.radius), 255, -1);
    else if (r.shapeType == "ellipse")
        cv::ellipse(mask, c, {qRound(r.rx), qRound(r.ry)}, 0, 0, 360, 255, -1);
    else if (r.shapeType == "rect")
        cv::rectangle(mask, {qRound(r.x), qRound(r.y)}, {qRound(r.x + r.width), qRound(r.y + r.height)},
                      255, -1);
    else {
        std::vector<cv::Point> points;
        for (auto p : r.path().toFillPolygon())
            points.emplace_back(qRound(p.x()), qRound(p.y()));
        cv::fillPoly(mask, std::vector<std::vector<cv::Point>>{points}, 255);
    }
    return mask;
}
ImageFrame executeTask(IOperator& op, const ImageFrame& input, const TaskSpec& task) {
    QString error;
    if (!op.validate(task.params, error))
        throw error;
    const auto& roi = task.roi;
    if (roi.enabled) {
        require(!input.empty() && task.typeId != "read", trDemo("Missing input"));
        roi.validate({input.mat.cols, input.mat.rows});
    }
    if (roi.mask)
        require(roi.enabled && op.supportsRoi(), trDemo("Mask unavailable"));
    ImageFrame output;
    if (!op.execute(input, output, task.params, error))
        throw error;
    if (roi.mask) {
        require(input.mat.size() == output.mat.size() && input.mat.type() == output.mat.type() &&
                    input.format == output.format,
                trDemo("Mask unavailable"));
        auto merged = input.mat.clone();
        output.mat.copyTo(merged, makeMask(roi, input.mat.size()));
        output.mat = merged;
    }
    return output;
}
