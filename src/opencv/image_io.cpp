#include "opencv/image_io.h"

#include <opencv2/imgcodecs.hpp>

#include <windows.h>

#include <cstdio>
#include <vector>

namespace wp {

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr,
                                        nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), s.data(), n, nullptr, nullptr);
    return s;
}

namespace {

// 整个文件读进内存；失败返回空
std::vector<uchar> ReadAllBytes(const std::wstring& wpath) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, wpath.c_str(), L"rb") != 0 || f == nullptr) return {};

    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return {};
    }
    const long size = std::ftell(f);
    if (size <= 0) {
        std::fclose(f);
        return {};
    }
    std::fseek(f, 0, SEEK_SET);

    std::vector<uchar> buf(static_cast<size_t>(size));
    const size_t got = std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);

    if (got != buf.size()) return {};
    return buf;
}

bool WriteAllBytes(const std::wstring& wpath, const std::vector<uchar>& bytes) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, wpath.c_str(), L"wb") != 0 || f == nullptr) return false;
    const size_t put = std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    return put == bytes.size();
}

std::string ExtensionOf(const std::string& path) {
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= path.size()) return ".png";
    return path.substr(dot);
}

} // namespace

cv::Mat Imread(const std::string& utf8Path, int flags) {
    const std::wstring wpath = Utf8ToWide(utf8Path);
    if (wpath.empty()) return {};

    const std::vector<uchar> bytes = ReadAllBytes(wpath);
    if (bytes.empty()) {
        LogInfo("[io] 读取文件失败（可能不存在或无权限）：%s", utf8Path.c_str());
        return {};
    }

    const cv::Mat decoded = cv::imdecode(bytes, flags);
    if (decoded.empty()) {
        LogInfo("[io] imdecode 失败（格式不支持或文件损坏）：%s", utf8Path.c_str());
    }
    return decoded;
}

bool Imwrite(const std::string& utf8Path, const cv::Mat& img) {
    if (img.empty()) return false;

    const std::wstring wpath = Utf8ToWide(utf8Path);
    if (wpath.empty()) return false;

    std::vector<uchar> bytes;
    if (!cv::imencode(ExtensionOf(utf8Path), img, bytes)) {
        LogInfo("[io] imencode 失败：%s", utf8Path.c_str());
        return false;
    }
    return WriteAllBytes(wpath, bytes);
}

} // namespace wp
