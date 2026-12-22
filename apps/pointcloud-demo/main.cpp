// 点云读取验证：PLY / PCD → PointCloudView。
//
// 用法：pointcloud_demo.exe [文件路径]（.ply / .pcd；路径含中文/空格都行）
// 不带文件时：生成示例 PLY（二进制）写进 %TEMP% 再读回（同时验证写读闭环与解析器）。
// 按钮「示例 PLY」「示例 PCD」分别写不同的临时文件再读回：PLY 带逐点色，PCD 无颜色 → 单色。
#include "platform/win32/host.h"
#include "platform/win32/file_dialog.h"
#include "common/app_args.h"

#include "opencv/pointcloud_io.h"
#include "ui/controls/button.h"
#include "ui/controls/point_cloud_view.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "pointcloud_demo_layout_xml.h"

namespace {

std::string g_givenPath;

std::vector<wp::Point3> MakeSamplePoints() {
    std::vector<wp::Point3> pts;
    // 螺旋 3 万点：绕 Z 轴 5 圈，半径渐收
    const int kN = 30000;
    for (int i = 0; i < kN; ++i) {
        const wp::f32 t = static_cast<wp::f32>(i) / static_cast<wp::f32>(kN);
        const wp::f32 a = t * 6.2831853f * 5.0f;
        const wp::f32 r = 1.0f - 0.55f * t;
        pts.push_back(wp::Point3{ r * std::cos(a), r * std::sin(a), -0.9f + 1.9f * t });
    }
    // 波纹面 120×120 = 1.44 万点（垫在下方）
    const int kG = 120;
    for (int iy = 0; iy < kG; ++iy) {
        for (int ix = 0; ix < kG; ++ix) {
            const wp::f32 u = -1.4f + 2.8f * static_cast<wp::f32>(ix) / static_cast<wp::f32>(kG - 1);
            const wp::f32 v = -1.4f + 2.8f * static_cast<wp::f32>(iy) / static_cast<wp::f32>(kG - 1);
            pts.push_back(wp::Point3{ u, v, -1.15f + 0.12f * std::sin(std::sqrt(u * u + v * v) * 6.0f) });
        }
    }
    return pts;
}

wp::Color Ramp(wp::f32 t) {
    const wp::Color c0{ 0.16f, 0.38f, 0.86f };
    const wp::Color c1{ 0.20f, 0.78f, 0.62f };
    const wp::Color c2{ 0.96f, 0.76f, 0.20f };
    t = std::clamp(t, 0.0f, 1.0f);
    if (t < 0.5f) return wp::Mix(c0, c1, t * 2.0f);
    return wp::Mix(c1, c2, (t - 0.5f) * 2.0f);
}

std::vector<wp::Color> MakeSampleColors(const std::vector<wp::Point3>& pts) {
    std::vector<wp::Color> cols;
    cols.reserve(pts.size());
    for (const wp::Point3& p : pts) cols.push_back(Ramp((p.z + 1.2f) / 2.3f));
    return cols;
}

wp::u8 ToU8(wp::f32 v) { return static_cast<wp::u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

std::string TempPath(const wchar_t* name) {
    wchar_t dir[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, dir) == 0) return {};
    return wp::ToUtf8(std::wstring(dir) + name);
}

// 写示例 PLY（binary_little_endian + uchar 逐点色）——也顺带覆盖解析器的颜色路径
bool WritePlyBinary(const std::string& path, const std::vector<wp::Point3>& pts,
                    const std::vector<wp::Color>& cols) {
    FILE* f = _wfopen(wp::ToWide(path).c_str(), L"wb");
    if (!f) return false;
    std::string hdr = "ply\nformat binary_little_endian 1.0\ncomment wplite pointcloud_demo sample\n";
    hdr += "element vertex " + std::to_string(pts.size()) + "\n";
    hdr += "property float x\nproperty float y\nproperty float z\n";
    hdr += "property uchar red\nproperty uchar green\nproperty uchar blue\n";
    hdr += "end_header\n";
    bool ok = std::fwrite(hdr.data(), 1, hdr.size(), f) == hdr.size();
    const bool hasCols = cols.size() == pts.size();
    for (size_t i = 0; ok && i < pts.size(); ++i) {
        const float xyz[3] = { pts[i].x, pts[i].y, pts[i].z };
        if (std::fwrite(xyz, sizeof(float), 3, f) != 3) { ok = false; break; }
        if (hasCols) {
            const wp::u8 rgb[3] = { ToU8(cols[i].r), ToU8(cols[i].g), ToU8(cols[i].b) };
            if (std::fwrite(rgb, 1, 3, f) != 3) { ok = false; break; }
        }
    }
    std::fclose(f);
    return ok;
}

// 写示例 PCD（ASCII，只有 x y z → 读回是单色）
bool WritePcdAscii(const std::string& path, const std::vector<wp::Point3>& pts) {
    FILE* f = _wfopen(wp::ToWide(path).c_str(), L"wb");
    if (!f) return false;
    std::fprintf(f, "# .PCD v0.7 - Point Cloud Data file format\nVERSION 0.7\n");
    std::fprintf(f, "FIELDS x y z\nSIZE 4 4 4\nTYPE F F F\nCOUNT 1 1 1\n");
    std::fprintf(f, "WIDTH %zu\nHEIGHT 1\nVIEWPOINT 0 0 0 1 0 0 0\nPOINTS %zu\nDATA ascii\n", pts.size(), pts.size());
    bool ok = true;
    for (size_t i = 0; ok && i < pts.size(); ++i) {
        if (std::fprintf(f, "%.5f %.5f %.5f\n", pts[i].x, pts[i].y, pts[i].z) < 0) ok = false;
    }
    std::fclose(f);
    return ok;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)wp::PointCloudView::StaticType();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring a = argv[i];
            if (a.rfind(L"--layout=", 0) == 0 || a.rfind(L"--theme=", 0) == 0) continue;
            g_givenPath = wp::ToUtf8(a);
        }
        LocalFree(argv);
    }

    auto points = std::make_shared<std::vector<wp::Point3>>(MakeSamplePoints());
    auto colors = std::make_shared<std::vector<wp::Color>>(MakeSampleColors(*points));

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = pointclouddemo::kLayoutXml;

    options.onLayoutLoaded = [points, colors](wp::Element* root) {
        auto* view = dynamic_cast<wp::PointCloudView*>(root->FindById("cloud"));
        if (!view) return;

        auto setStatus = [root](const std::string& s) {
            if (auto* tb = dynamic_cast<wp::TextBlock*>(root->FindById("status"))) {
                tb->text = s;
                tb->InvalidateVisual();
            }
        };
        auto loadFrom = [view, setStatus](const std::string& path) {
            wp::PointCloudData d = wp::LoadPointCloud(path);
            if (!d.ok) {
                setStatus("读取失败：" + d.error + "  →  " + path);
                return;
            }
            const size_t n = d.points.size();
            const bool colored = d.HasColors();
            view->SetPoints(std::move(d.points), std::move(d.colors));
            char buf[520];
            std::snprintf(buf, sizeof(buf), "已读取 %zu 个点（%s）· %s", n, colored ? "逐点颜色" : "单色",
                          path.c_str());
            setStatus(buf);
        };
        auto loadSamplePly = [loadFrom, points, colors, setStatus]() {
            const std::string p = TempPath(L"wplite_pc_sample.ply");
            if (p.empty() || !WritePlyBinary(p, *points, *colors)) {
                setStatus("写临时示例 PLY 失败（%TEMP% 不可写？）");
                return;
            }
            loadFrom(p);
        };
        auto loadSamplePcd = [loadFrom, points, setStatus]() {
            const std::string p = TempPath(L"wplite_pc_sample.pcd");
            if (p.empty() || !WritePcdAscii(p, *points)) {
                setStatus("写临时示例 PCD 失败（%TEMP% 不可写？）");
                return;
            }
            loadFrom(p);
        };

        // 启动数据：有命令行文件读文件，否则走示例 PLY（二进制 + 颜色）
        if (!g_givenPath.empty()) loadFrom(g_givenPath);
        else loadSamplePly();

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnOpen"))) {
            b->clickHandler = [loadFrom]() {
                const std::string p = wp::FileDialog::OpenFile(
                    nullptr, "打开点云文件",
                    "点云文件|*.ply;*.pcd|PLY (*.ply)|*.ply|PCD (*.pcd)|*.pcd|所有文件|*.*");
                if (p.empty()) return; // 用户取消
                loadFrom(p);
            };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnPly"))) {
            b->clickHandler = loadSamplePly;
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnPcd"))) {
            b->clickHandler = loadSamplePcd;
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnReset"))) {
            b->clickHandler = [view]() { view->ResetView(); };
        }
    };

    return wp::RunApp(options);
}
