// 机器视觉专有算法：卡尺抓边 / 抓顶点 / 抓圆。
//
// 直接以 cv:: 类型进出，失败用 bool + 空结果表达，API 按 C++ 习惯组织。
//
// 算法约定（保持不变）：
//   - 旋转矩形的 4 角按 OpenCV RotatedRect.points() 顺序（顺时针），
//     p0-p1 左边、p1-p2 上边、p2-p3 右边、p3-p0 下边
//   - 卡尺沿 ROI 内的平行扫描线采样灰度，中心差分求导，
//     导数局部极值做抛物线插值得到亚像素位置
//   - smoothRadius 造成导数幅值缩小 (2r+1) 倍，需要乘回去，
//     这样 edgeStrength 才代表"真实灰度差"
#pragma once

#include "core/base.h"

#include <opencv2/core.hpp>

#include <vector>

namespace wp::vision {

enum class ScanDirection {
    LeftToRight,
    RightToLeft,
    TopToBottom,
    BottomToTop,
};

enum class Polarity {
    Any,
    DarkToLight, // 沿扫描方向亮度上升
    LightToDark, // 沿扫描方向亮度下降
};

struct EdgePoint {
    cv::Point2f pt{};
    float magnitude = 0.0f; // |dI/ds|，尺度同"灰度差"
    int polarity = 0;       // +1 暗→亮，-1 亮→暗
    int lineIndex = -1;     // 产生这个点的扫描线序号
};

struct EdgeResult {
    bool ok = false;
    std::vector<EdgePoint> points;                    // 全部边缘点，按扫描线顺序
    std::vector<std::vector<cv::Point2f>> groups;     // 按"第几条边"分组
    std::vector<cv::Vec4f> lines;                     // 每组的拟合直线 (vx, vy, x0, y0)
    std::vector<std::pair<cv::Point2f, cv::Point2f>> segments; // 每组的线段端点（便于画图）
    std::vector<int> inlierCounts;                    // 每组 RANSAC 内点数
    std::vector<int> outlierCounts;                   // 每组被剔除的歪点数
    std::string message;
};

struct EdgeParams {
    ScanDirection direction = ScanDirection::LeftToRight;
    float scanInterval = 10.0f; // 扫描线间距（像素）
    float edgeStrength = 20.0f; // 最小灰度差
    Polarity polarity = Polarity::Any;
    int smoothRadius = 1;       // 0 = 不平滑
    bool allEdges = false;      // false = 每条线只留一条边
    int edgeIndex = 1;          // allEdges=false 时保留第几条（1 基，超出取最后一条）
};

// 灰度图（CV_8UC1）上的卡尺抓边
EdgeResult FindEdge(const cv::Mat& gray, const cv::RotatedRect& roi, const EdgeParams& params);

struct VertexResult {
    bool ok = false;
    cv::Point2f pt{};
    float magnitude = 0.0f;
    int polarity = 0;
    int scanLine = -1;
    std::vector<EdgePoint> points; // 每条扫描线的首个边缘点（可视化用）
    std::string message;
};

VertexResult FindVertex(const cv::Mat& gray, const cv::RotatedRect& roi, const EdgeParams& params);

struct CircleParams {
    cv::Point2f center{};
    float innerRadius = 10.0f;
    float outerRadius = 30.0f;
    float startAngleDeg = 0.0f; // 0 = +X 轴；正值在图像坐标（y 向下）里视觉顺时针
    float endAngleDeg = 360.0f;
    float edgeStrength = 20.0f;
    Polarity polarity = Polarity::Any;
    bool outsideIn = false; // true = 从外向内扫描（取最外圈）
    float angleStepDeg = 1.0f;
    int smoothRadius = 1;
    bool useRansac = true;
    float ransacThreshold = 2.0f;
};

struct CircleResult {
    bool ok = false;
    cv::Point2f center{};
    float radius = 0.0f;
    std::vector<EdgePoint> points;
    std::string message;
};

CircleResult FindCircle(const cv::Mat& gray, const CircleParams& params);

} // namespace wp::vision
