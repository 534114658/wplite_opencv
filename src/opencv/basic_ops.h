// OpenCV 基础算子：灰度化 / Canny / 基准拷贝，附带耗时测量。
//
// 耗时只计算法本身，不含"Mat → BGRA → 上屏"的显示开销。
// repeats > 1 时取多次平均，用来压掉计时抖动。
#pragma once

#include "core/base.h"

#include <opencv2/core.hpp>

namespace wp {

struct TimedMat {
    cv::Mat mat;
    double ms = 0.0; // 单次平均耗时（毫秒）
    bool ok = false;
};

TimedMat ToGray(const cv::Mat& src, int repeats = 1);

TimedMat CannyEdges(const cv::Mat& src, double lowThreshold, double highThreshold, int repeats = 1);

// 空操作基准：clone 一遍。测速页用它对比"算法本身的成本"
TimedMat BenchCopy(const cv::Mat& src, int repeats = 1);

} // namespace wp
