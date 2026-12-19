// Unicode 路径安全的图片读写。
//
// 为什么需要这层：cv::imread / cv::imwrite 收的是 std::string，
// 而 OpenCV 在 Windows 上按 ANSI(当前代码页) 解释它，不是 UTF-8。
// 于是 "E:\目标+分割\images\a.png" 这种纯中文路径 imread 直接返回空 Mat，
// 报错还只说"打不开"，看不出是编码问题。
//
// 解法固定：UTF-8 → UTF-16 → _wfopen 读进内存 → cv::imdecode。
// 写同理，先 imencode 到内存再写文件（顺带避免 imwrite 因扩展名猜错格式）。
#pragma once

#include "core/base.h"

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>

#include <string>

namespace wp {

// utf8Path：UTF-8 编码的路径（和框架内部字符串一致）
cv::Mat Imread(const std::string& utf8Path, int flags = cv::IMREAD_UNCHANGED);

bool Imwrite(const std::string& utf8Path, const cv::Mat& img);

// UTF-8 ↔ UTF-16（Win32 转换的薄封装，供其他需要走宽字符 API 的地方复用）
std::wstring Utf8ToWide(const std::string& utf8);
std::string WideToUtf8(const std::wstring& wide);

} // namespace wp
