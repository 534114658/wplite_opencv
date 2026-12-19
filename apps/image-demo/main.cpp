// 图像显示验证：BGRA 上屏 / 缩放 / 平移 / 坐标换算。
//
// 不带参数时生成一张测试图（左红右蓝渐变 + 网格 + 圆）——
// 这同时是通道顺序的自检：B/R 颠倒的话红色和蓝色会互换。
// 带参数时用 OpenCV imread 读真实图片（需要 OpenCV 可用）。
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "ui/controls/image_view.h"
#include "ui/element.h"

#if WP_WITH_OPENCV
#include "opencv/mat_image.h"
#include <opencv2/imgcodecs.hpp>
#endif

#include <windows.h>
#include <shellapi.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

// 800x600 测试图：水平红→蓝渐变 + 白色网格 + 中心圆
void MakeTestImage(std::vector<wp::u8>& pixels, wp::u32& w, wp::u32& h) {
    w = 800;
    h = 600;
    pixels.assign(static_cast<size_t>(w) * h * 4u, 0);

    for (wp::u32 y = 0; y < h; ++y) {
        for (wp::u32 x = 0; x < w; ++x) {
            const wp::f32 t = static_cast<wp::f32>(x) / static_cast<wp::f32>(w - 1);
            // BGRA：B 随 t 增大，R 随 t 减小 → 左红右蓝
            wp::u8 b = static_cast<wp::u8>(255.0f * t);
            wp::u8 g = static_cast<wp::u8>(40.0f + 60.0f * (1.0f - std::fabs(t - 0.5f) * 2.0f));
            wp::u8 r = static_cast<wp::u8>(255.0f * (1.0f - t));

            // 网格线
            if (x % 100 == 0 || y % 100 == 0) {
                b = g = r = 235;
            }

            // 中心圆（白）
            const wp::f32 dx = static_cast<wp::f32>(x) - w * 0.5f;
            const wp::f32 dy = static_cast<wp::f32>(y) - h * 0.5f;
            if (std::sqrt(dx * dx + dy * dy) < 120.0f) {
                b = g = r = 255;
            }

            const size_t i = (static_cast<size_t>(y) * w + x) * 4u;
            pixels[i + 0] = b;
            pixels[i + 1] = g;
            pixels[i + 2] = r;
            pixels[i + 3] = 255;
        }
    }
}

} // namespace

class ImageViewModel : public wp::Object {
public:
    wp::i32 page = 0;
    std::string info;
    std::string status = "滚轮缩放 / 拖动平移";

    WP_OBJECT_BODY(ImageViewModel)
};

WP_TYPE_BEGIN(ImageViewModel, "ImageViewModel", wp::Object)
    WP_PROP(ti, ImageViewModel, "page", page, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, ImageViewModel, "info", info, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, ImageViewModel, "status", status, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

namespace {

#include "image_demo_layout_xml.h" // 布局编译期内嵌（CMake 生成），不依赖外部文件

// 从根元素里按类型找第一个 ImageView（演示用；正式项目会用 id 查找）
wp::ImageView* FindImageView(wp::Element* e) {
    if (!e) return nullptr;
    if (auto* iv = dynamic_cast<wp::ImageView*>(e)) return iv;
    for (auto& c : e->Children()) {
        if (auto* found = FindImageView(c.get())) return found;
    }
    return nullptr;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)ImageViewModel::StaticType();

    ImageViewModel vm;
    std::vector<wp::u8> pixels;
    wp::u32 w = 0, h = 0;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring fileArg;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring a = argv[i];
            if (a.rfind(L"--layout=", 0) != 0) fileArg = a;
        }
        LocalFree(argv);
    }

    bool usedFile = false;
#if WP_WITH_OPENCV
    if (!fileArg.empty()) {
        const cv::Mat mat = cv::imread(wp::ToUtf8(fileArg), cv::IMREAD_UNCHANGED);
        if (!mat.empty()) {
            auto bd = wp::MatToBgra(mat);
            if (bd.Valid()) {
                pixels = std::move(bd.pixels);
                w = bd.width;
                h = bd.height;
                usedFile = true;
            }
        }
    }
#endif

    if (!usedFile) MakeTestImage(pixels, w, h);

    char buf[256];
    std::snprintf(buf, sizeof(buf), "%ux%u  %s", w, h, usedFile ? "（文件）" : "（内建测试图）");
    vm.info = buf;

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = imagedemo::kLayoutXml; // 编译期内嵌，双击即跑
    options.onLayoutLoaded = [&vm, &pixels, w, h](wp::Element* root) {
        root->SetDataContext(&vm);
        if (auto* iv = FindImageView(root)) {
            // SetPixels 拷贝一份，ViewModel 与像素缓冲不必活得比窗口久
            iv->SetPixels(pixels, w, h);
            wp::LogInfo("[image] 已载入 %ux%u", w, h);
        } else {
            wp::LogInfo("[image] 没找到 ImageView");
        }
    };

    return wp::RunApp(options);
}