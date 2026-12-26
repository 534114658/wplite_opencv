// 参数化胶凳生成器（无实物样品 → 程序建模出"标准件"）：
//   座面（圆角矩形板）+ 4 条圆柱腿（fuse 成一体，模拟注塑件）+ 分型线披锋圈（薄壁方环）。
//
// 用途：
//   1) 写出 STEP 文件 —— 当作"客户 CAD"，走 step_io 的完整读入链路做演示/测试；
//   2) 直接出 TriMesh —— 虚拟相机（P4）拿它渲深度图、孪生场景拿它摆工件。
//
// 披锋（flash）建模约定：沿座面底边（分型线）向外一圈的薄壁方环，
//   外扩 flashOutset、壁厚 flashThickness、高度 flashBandH——真件披锋是不规则薄翅，
//   这里规则化即可满足"识别/轨迹规划/预演"的几何需求，将来换真 CAD 时整体替换。
//
// 本头文件直接使用 OCCT 类型：只在 WP_WITH_STEP 构建里被编译/引用（wplite_opencv 内部）。
#pragma once

#include "core/geom3d.h"

#include <TopoDS_Shape.hxx>

#include <string>

namespace wp {

struct StoolParams {
    // 座面：宽×深×总高×板厚（mm）
    f32 seatW = 380.0f;
    f32 seatD = 380.0f;
    f32 seatH = 430.0f;
    f32 seatT = 35.0f;
    f32 seatFillet = 15.0f;      // 座面四条竖直棱的圆角（观感更像注塑件）

    // 腿：圆柱半径 / 从座面边缘向内缩进
    f32 legR = 18.0f;
    f32 legInset = 55.0f;

    // 披锋圈：沿分型线（座面底面）向外一圈
    f32 flashOutset = 2.5f;      // 向外伸出量
    f32 flashThickness = 1.2f;   // 壁厚
    f32 flashBandH = 8.0f;       // 高度（骑在分型线上）
};

struct StoolShapes {
    TopoDS_Shape body;           // 座面+腿（fuse 一体）
    TopoDS_Shape flash;          // 披锋圈（独立，便于单独上色/生成作业路径）
    bool ok = false;
    std::string error;
};

StoolShapes BuildStool(const StoolParams& p);

// 生成并写出 STEP 文件（含 body/flash 两个 solid；UTF-8 路径，内部经临时 ASCII 文件+改名绕宽字符）
bool WriteStoolStep(const StoolParams& p, const std::string& utf8Path);

// 生成 TriMesh（body 在前、flash 在后，方便按段分色）
TriMesh StoolToMesh(const StoolParams& p, f32 deflectionMM = 0.3f);

} // namespace wp
