#include "opencv/mat_image.h"

#include <opencv2/imgproc.hpp>

#include <cstring>

namespace wp {

namespace {

// 深度归一：16U/32F 等统一压到 8 位（显示用途，不做线性映射）
cv::Mat NormalizeDepth(const cv::Mat& mat) {
    if (mat.depth() == CV_8U) return mat;

    cv::Mat out;
    if (mat.depth() == CV_32F || mat.depth() == CV_64F) {
        double lo = 0.0, hi = 0.0;
        cv::minMaxLoc(mat.reshape(1), &lo, &hi);
        if (hi <= 1.0001) {
            mat.convertTo(out, CV_8U, 255.0); // 归一化浮点（0..1）
        } else if (hi > lo) {
            mat.convertTo(out, CV_8U, 255.0 / (hi - lo), -lo * 255.0 / (hi - lo));
        } else {
            mat.convertTo(out, CV_8U);
        }
        return out;
    }

    // 16U / 32S 等：按位深压缩
    const double scale = 255.0 / 65535.0;
    mat.convertTo(out, CV_8U, (mat.depth() == CV_16U) ? scale : 1.0);
    return out;
}

} // namespace

BitmapData GrayToBgra(const cv::Mat& gray) {
    BitmapData out;
    if (gray.empty()) return out;

    cv::Mat src = NormalizeDepth(gray);
    if (src.channels() != 1) {
        cv::Mat g;
        cv::cvtColor(src, g, src.channels() == 4 ? cv::COLOR_BGRA2GRAY : cv::COLOR_BGR2GRAY);
        src = g;
    }

    cv::Mat bgra;
    cv::cvtColor(src, bgra, cv::COLOR_GRAY2BGRA);

    out.width = static_cast<u32>(bgra.cols);
    out.height = static_cast<u32>(bgra.rows);
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    std::memcpy(out.pixels.data(), bgra.data, out.pixels.size());
    return out;
}

BitmapData MatToBgra(const cv::Mat& mat) {
    BitmapData out;
    if (mat.empty()) return out;

    cv::Mat src = NormalizeDepth(mat);
    const int ch = src.channels();
    if (ch != 1 && ch != 3 && ch != 4) return out;

    // 已是 4 通道：OpenCV 的内存布局就是 B,G,R,A 字节序，与 D2D 的 B8G8R8A8 一致
    if (ch == 4) {
        cv::Mat cont = src.isContinuous() ? src : src.clone();
        out.width = static_cast<u32>(cont.cols);
        out.height = static_cast<u32>(cont.rows);
        out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
        std::memcpy(out.pixels.data(), cont.data, out.pixels.size());
        return out;
    }

    cv::Mat bgra;
    if (ch == 3) {
        cv::cvtColor(src, bgra, cv::COLOR_BGR2BGRA);
    } else {
        cv::cvtColor(src, bgra, cv::COLOR_GRAY2BGRA);
    }

    out.width = static_cast<u32>(bgra.cols);
    out.height = static_cast<u32>(bgra.rows);
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    std::memcpy(out.pixels.data(), bgra.data, out.pixels.size());
    return out;
}

} // namespace wp
