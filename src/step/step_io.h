// STEP（ISO 10303-21）读取 → TriMesh（三角化网格 + 棱线折线）。
//
// 分层约定：本头文件不暴露任何 OCCT 类型——wplite_opencv 里做 STEP→TriMesh，
// wplite 侧（MeshView 等 UI 控件）只吃 TriMesh，与 pointcloud_io 同一套路。
//
// 依赖：OCCT（STEPControl_Reader / BRepMesh_IncrementalMesh），经 WP_WITH_STEP 开关。
// 单位：读入统一转成 mm（OCCT 默认 xstep.cascade.unit=MM）。
// 中文路径：OCCT 的 ReadFile 不吃宽字符 → 本模块自己按宽路径读文件进内存，
//          走 ReadStream 绕开文件系统编码问题（vision_demo 中文路径踩过的同款坑）。
#pragma once

#include "core/geom3d.h"

#include <string>

namespace wp {

struct StepLoadResult {
    TriMesh mesh;          // ok=false 时 mesh.ok=false 且 mesh.error 有原因

    i32 solids = 0;        // 实体数
    i32 faces = 0;         // 面数
    i32 edges = 0;         // 离散成折线的边数
    f32 loadMs = 0.0f;     // STEP 解析+传输耗时
    f32 meshMs = 0.0f;     // 三角化+收集耗时
    f32 deflection = 0.0f; // 本次三角化弦高（mm）

    bool ok = false;
    std::string error;     // ok=false 时的中文原因（含哪一步失败）
};

// 读 STEP 并三角化。
//   deflectionMM : 三角化弦高（越小越细越慢；0.3mm 对 400mm 级零件约几十万面）
//   angularDeg   : 角度偏差（限制大曲率面（圆柱腿）的细分）
StepLoadResult LoadStepMesh(const std::string& utf8Path, f32 deflectionMM = 0.3f, f32 angularDeg = 0.5f);

} // namespace wp
