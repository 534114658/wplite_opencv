// step 目录内部共享：OCCT shape → TriMesh。
// 仅被 step/*.cpp include（内部头），不进任何对外头文件。
#pragma once

#include <BRepMesh_IncrementalMesh.hxx>
#include <TopoDS_Shape.hxx>

#include "core/geom3d.h"

namespace wp {

// 三角化 shape 并收集三角形 + 棱线折线。
//   deflectionMM / angularDeg：弦高 / 角度偏差
//   faceCount / edgeCount：可空，带回面数 / 折线数
// 注意：会就地触发 BRepMesh_IncrementalMesh（同一 shape 重复调用可复用已有三角化）。
TriMesh MeshShape(const TopoDS_Shape& shape, f32 deflectionMM, f32 angularDeg,
                  i32* faceCount = nullptr, i32* edgeCount = nullptr);

} // namespace wp
