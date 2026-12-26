// step_demo：STEP（.step/.stp）→ OCCT 三角化 → MeshView 面着色显示（P2 形态）。
//
// 验收点：
//   1. 「生成胶凳 STEP 并加载」：无 CAD 也能造出标准件（座面+腿+披锋圈），
//      走"写 STEP 文件 → LoadStepMesh 读回"的完整链路（而不是内存直通）；
//   2. 「打开 STEP…」：能读外部 STEP（中文/空格路径经 ReadStream 绕宽字符）；
//   3. MeshView：面着色（flat Lambert）+ 棱线遮挡正确 + 地面网格 + 轨道交互；
//   4. 状态条给出统计：实体/面/边/三角形 + 解析/三角化耗时。
#include "platform/win32/host.h"
#include "platform/win32/file_dialog.h"
#include "common/app_args.h"

#include "step/step_io.h"
#include "step/stool_model.h"

#include "ui/controls/button.h"
#include "ui/controls/mesh_view.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "step_demo_layout_xml.h"

namespace {

constexpr const char* kDefaultStoolStep = "F:/code/WPF/wplite_opencv/models/stool.step";

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)wp::MeshView::StaticType();

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = stepdemo::kLayoutXml;

    options.onLayoutLoaded = [](wp::Element* root) {
        auto* view = dynamic_cast<wp::MeshView*>(root->FindById("view"));
        if (!view) return;

        auto setStatus = [root](const std::string& s) {
            if (auto* tb = dynamic_cast<wp::TextBlock*>(root->FindById("status"))) {
                tb->text = s;
                tb->InvalidateVisual();
            }
        };

        // STEP → TriMesh → MeshView + 统计
        auto loadAndShow = [view, setStatus](const std::string& path) {
            setStatus("正在读取 " + path + " …");
            wp::StepLoadResult r = wp::LoadStepMesh(path, 0.3f, 0.5f);
            if (!r.ok) {
                setStatus("读取失败：" + r.error);
                return;
            }
            const size_t triCount = r.mesh.TriangleCount();
            view->SetMesh(std::move(r.mesh)); // mesh 被 move，计数要提前取

            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "实体 %d · 面 %d · 棱线 %d → 三角形 %zu（弦高 %.2fmm）｜解析 %.0fms · 网格 %.0fms",
                          r.solids, r.faces, r.edges, triCount,
                          static_cast<double>(r.deflection), static_cast<double>(r.loadMs),
                          static_cast<double>(r.meshMs));
            setStatus(std::string("已加载 ") + path + "\n" + buf);
        };

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnGen"))) {
            b->clickHandler = [loadAndShow, setStatus]() {
                if (!wp::WriteStoolStep(wp::StoolParams{}, kDefaultStoolStep)) {
                    setStatus("生成胶凳 STEP 失败：" + std::string(kDefaultStoolStep));
                    return;
                }
                loadAndShow(kDefaultStoolStep);
            };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnOpen"))) {
            b->clickHandler = [loadAndShow]() {
                const std::string p = wp::FileDialog::OpenFile(nullptr, "打开 STEP 文件",
                                                               "STEP 文件|*.step;*.stp|所有文件|*.*");
                if (!p.empty()) loadAndShow(p);
            };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnReset"))) {
            b->clickHandler = [view]() { view->ResetView(); };
        }
    };

    return wp::RunApp(options);
}
