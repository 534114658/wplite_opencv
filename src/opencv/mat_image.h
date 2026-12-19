// OpenCV 图像 → 渲染层像素缓冲的桥。
//
// 只做「像素格式归一」这一件事：把 cv::Mat 的任意常见深度/通道转成
// Direct2D 的 B8G8R8A8_UNORM 布局（BGRA，行连续）。上屏由 paint 层负责。
#pragma once

#include "core/base.h"

#include <opencv2/core.hpp>

#include <vector>

namespace wp {

// BGRA8 像素缓冲（D2D 的 B8G8R8A8_UNORM 直通布局）
struct BitmapData {
    u32 width = 0;
    u32 height = 0;
    std::vector<u8> pixels;

    bool Valid() const { return width > 0 && height > 0 && !pixels.empty(); }
};

// 支持 CV_8U/16U/32F 深度 × 1/3/4 通道（其余返回无效）
BitmapData MatToBgra(const cv::Mat& mat);

// 单通道 8 位灰度 → BGRA（灰度页/掩膜预览用）
BitmapData GrayToBgra(const cv::Mat& gray);

} // namespace wp
