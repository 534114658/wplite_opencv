#include "step/stool_model.h"
#include "step/step_mesh_internal.h"

#include "core/base.h" // ToWide

// ---- OCCT ----
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <windows.h> // GetTempPathA / MoveFileExW（绕 OCCT 不吃宽字符路径）

namespace wp {

namespace {

bool IsVerticalEdge(const TopoDS_Edge& edge) {
    // 盒子的竖直棱：两端点 x/y 相同、z 不同
    try {
        const BRepAdaptor_Curve curve(edge);
        if (curve.GetType() != GeomAbs_Line) return false;
        const gp_Pnt a = curve.Value(curve.FirstParameter());
        const gp_Pnt b = curve.Value(curve.LastParameter());
        constexpr f64 kTol = 1.0e-6;
        return std::abs(a.X() - b.X()) < kTol && std::abs(a.Y() - b.Y()) < kTol &&
               std::abs(a.Z() - b.Z()) > kTol;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

StoolShapes BuildStool(const StoolParams& p) {
    StoolShapes r;
    const f32 hw = p.seatW * 0.5f;
    const f32 hd = p.seatD * 0.5f;
    const f32 zSeatBottom = p.seatH - p.seatT; // 分型线高度（座面底面）

    try {
        // ---- 座面：圆角矩形板 ----
        TopoDS_Shape seat = BRepPrimAPI_MakeBox(gp_Pnt(-hw, -hd, zSeatBottom),
                                                static_cast<double>(p.seatW),
                                                static_cast<double>(p.seatD),
                                                static_cast<double>(p.seatT)).Shape();
        if (p.seatFillet > 0.5f) {
            BRepFilletAPI_MakeFillet mk(seat);
            int filleted = 0;
            for (TopExp_Explorer ex(seat, TopAbs_EDGE); ex.More(); ex.Next()) {
                const TopoDS_Edge edge = TopoDS::Edge(ex.Current());
                if (IsVerticalEdge(edge)) {
                    mk.Add(static_cast<double>(p.seatFillet), edge);
                    ++filleted;
                }
            }
            if (filleted > 0) seat = mk.Shape();
        }

        // ---- 4 条圆柱腿（插进座面 6mm 保证 fuse 干净） ----
        TopoDS_Shape body = seat;
        const f32 legH = zSeatBottom + 6.0f;
        const f32 legX = hw - p.legInset;
        const f32 legY = hd - p.legInset;
        const gp_Dir zDir(0, 0, 1);
        const gp_Pnt legPos[4] = { {-legX, -legY, 0}, {legX, -legY, 0}, {-legX, legY, 0}, {legX, legY, 0} };
        for (int i = 0; i < 4; ++i) {
            const TopoDS_Shape leg = BRepPrimAPI_MakeCylinder(
                gp_Ax2(legPos[i], zDir), static_cast<double>(p.legR),
                static_cast<double>(legH)).Shape();
            body = BRepAlgoAPI_Fuse(body, leg).Shape();
        }
        r.body = body;

        // ---- 披锋圈：座面四周的薄壁方环（骑在分型线上） ----
        const f32 o = p.flashOutset;
        const f32 th = p.flashThickness;
        const f32 fb = p.flashBandH;
        const f32 z0 = zSeatBottom - fb * 0.5f; // 一半在座面下、一半齐座面底
        // 外框
        TopoDS_Shape outer = BRepPrimAPI_MakeBox(
            gp_Pnt(-hw - o, -hd - o, z0),
            static_cast<double>(p.seatW + 2.0 * o),
            static_cast<double>(p.seatD + 2.0 * o),
            static_cast<double>(fb)).Shape();
        // 内框（比外框上下各多 2mm，保证布尔干净）
        TopoDS_Shape inner = BRepPrimAPI_MakeBox(
            gp_Pnt(-hw - o + th, -hd - o + th, z0 - 2.0f),
            static_cast<double>(p.seatW + 2.0 * (o - th)),
            static_cast<double>(p.seatD + 2.0 * (o - th)),
            static_cast<double>(fb + 4.0)).Shape();
        r.flash = BRepAlgoAPI_Cut(outer, inner).Shape();

        r.ok = true;
    } catch (const Standard_Failure& sf) {
        r.ok = false;
        r.error = std::string("胶凳建模失败：") + sf.what();
    }
    return r;
}

bool WriteStoolStep(const StoolParams& p, const std::string& utf8Path) {
    const StoolShapes s = BuildStool(p);
    if (!s.ok) {
        LogInfo("[step] BuildStool 失败：%s", s.error.c_str());
        return false;
    }

    STEPControl_Writer writer;
    if (writer.Transfer(s.body, STEPControl_AsIs) != IFSelect_RetDone) {
        LogInfo("[step] STEP Transfer(body) 失败");
        return false;
    }
    if (writer.Transfer(s.flash, STEPControl_AsIs) != IFSelect_RetDone) {
        LogInfo("[step] STEP Transfer(flash) 失败");
        return false;
    }

    // OCCT 的 Write 只吃 ASCII 路径 → 写到 %TEMP% 临时文件再改成 UTF-8 目标路径
    char tmp[MAX_PATH]{};
    if (!::GetTempPathA(MAX_PATH, tmp)) {
        LogInfo("[step] 取 %TEMP% 失败");
        return false;
    }
    const std::string tmpFile = std::string(tmp) + "wp_stool_gen.step";
    if (writer.Write(tmpFile.c_str()) != IFSelect_RetDone) {
        LogInfo("[step] STEP 写临时文件失败：%s", tmpFile.c_str());
        return false;
    }
    // 目标父目录不存在时先建
    const size_t slash = utf8Path.find_last_of("/\\");
    if (slash != std::string::npos) {
        const std::string dir = utf8Path.substr(0, slash);
        std::error_code ec;
        std::filesystem::create_directories(ToWide(dir), ec);
        if (ec) {
            LogInfo("[step] 建目录失败：%s（%s）", dir.c_str(), ec.message().c_str());
            ::DeleteFileA(tmpFile.c_str());
            return false;
        }
    }
    // 跨卷（%TEMP% 可能在 C:，目标在 F:）不能 MoveFile 改名（ERROR_NOT_SAME_DEVICE 实测踩过）
    // → 用 CopyFileW 复制 + 删临时文件
    if (!::CopyFileW(ToWide(tmpFile).c_str(), ToWide(utf8Path).c_str(), FALSE)) {
        LogInfo("[step] 复制到目标失败：%s -> %s（GetLastError=%lu）", tmpFile.c_str(), utf8Path.c_str(),
                ::GetLastError());
        ::DeleteFileA(tmpFile.c_str());
        return false;
    }
    ::DeleteFileA(tmpFile.c_str());
    LogInfo("[step] 已生成 %s（%zu 字节）", utf8Path.c_str(),
            static_cast<size_t>(std::filesystem::file_size(ToWide(utf8Path))));
    return true;
}

TriMesh StoolToMesh(const StoolParams& p, f32 deflectionMM) {
    const StoolShapes s = BuildStool(p);
    TriMesh mesh;
    if (!s.ok) {
        mesh.ok = false;
        mesh.error = s.error;
        return mesh;
    }
    mesh = MeshShape(s.body, deflectionMM, 0.5f);
    if (!mesh.ok) return mesh;
    const TriMesh flash = MeshShape(s.flash, std::max(0.08f, deflectionMM * 0.3f), 0.5f);
    if (!flash.ok) {
        mesh.ok = false;
        mesh.error = flash.error;
        return mesh;
    }
    mesh.Append(flash);
    return mesh;
}

} // namespace wp
