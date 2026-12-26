// step_selftest：命令行自测（不走 UI）。
//   1) WriteStoolStep：程序生成胶凳 STEP
//   2) LoadStepMesh：读回 + 三角化，打印统计
// 用途：隔离"OCCT 建模/解析"与"UI 交互"两类问题。
#include "step/step_io.h"
#include "step/stool_model.h"

#include "core/base.h"

#include <cstdio>

int main(int argc, char** argv) {
    const char* outPath = argc > 1 ? argv[1] : "F:/code/WPF/wplite_opencv/models/stool.step";
    std::printf("[1] 生成胶凳 STEP -> %s\n", outPath);
    const bool ok = wp::WriteStoolStep(wp::StoolParams{}, outPath);
    std::printf("    %s\n", ok ? "OK" : "FAILED（详见 %TEMP%\\wpflite.log 的 [step] 行）");
    if (!ok) return 1;

    std::printf("[2] 读回并三角化（弦高 0.3mm）\n");
    wp::StepLoadResult r = wp::LoadStepMesh(outPath, 0.3f, 0.5f);
    if (!r.ok) {
        std::printf("    FAILED: %s\n", r.error.c_str());
        return 2;
    }
    std::printf("    实体 %d · 面 %d · 棱线 %d · 三角形 %zu\n", r.solids, r.faces, r.edges,
                r.mesh.TriangleCount());
    std::printf("    顶点 %zu · 折线点 %zu\n", r.mesh.vertices.size(), r.mesh.PolylinePointCount());
    std::printf("    解析 %.0fms · 网格 %.0fms\n", static_cast<double>(r.loadMs),
                static_cast<double>(r.meshMs));
    const wp::Box3f b = r.mesh.Bounds();
    std::printf("    包围盒 (%.1f,%.1f,%.1f) - (%.1f,%.1f,%.1f)\n", static_cast<double>(b.mn.x),
                static_cast<double>(b.mn.y), static_cast<double>(b.mn.z), static_cast<double>(b.mx.x),
                static_cast<double>(b.mx.y), static_cast<double>(b.mx.z));
    std::printf("STEP 自测通过\n");
    return 0;
}
