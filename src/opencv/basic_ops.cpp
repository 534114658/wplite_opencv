#include "opencv/basic_ops.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <chrono>

namespace wp {

namespace {

using Clock = std::chrono::steady_clock;

double ElapsedMs(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

int ClampRepeats(int repeats) { return std::clamp(repeats, 1, 10000); }

} // namespace

TimedMat ToGray(const cv::Mat& src, int repeats) {
    TimedMat out;
    if (src.empty()) return out;

    const int n = ClampRepeats(repeats);
    const auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        if (src.channels() == 1) {
            out.mat = src; // 已经是灰度，不算拷贝（clone 放到外面统一做）
        } else {
            cv::cvtColor(src, out.mat, cv::COLOR_BGR2GRAY);
        }
    }
    const auto t1 = Clock::now();

    out.ms = ElapsedMs(t0, t1) / n;
    out.ok = !out.mat.empty();
    return out;
}

TimedMat CannyEdges(const cv::Mat& src, double lowThreshold, double highThreshold, int repeats) {
    TimedMat out;
    if (src.empty()) return out;

    cv::Mat gray;
    if (src.channels() == 1) {
        gray = src;
    } else {
        cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);
    }

    const int n = ClampRepeats(repeats);
    const auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        cv::Canny(gray, out.mat, lowThreshold, highThreshold);
    }
    const auto t1 = Clock::now();

    out.ms = ElapsedMs(t0, t1) / n;
    out.ok = !out.mat.empty();
    return out;
}

TimedMat BenchCopy(const cv::Mat& src, int repeats) {
    TimedMat out;
    if (src.empty()) return out;

    const int n = ClampRepeats(repeats);
    const auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        out.mat = src.clone();
    }
    const auto t1 = Clock::now();

    out.ms = ElapsedMs(t0, t1) / n;
    out.ok = !out.mat.empty();
    return out;
}

} // namespace wp
