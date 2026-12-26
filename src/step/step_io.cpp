#include "step/step_io.h"
#include "step/step_mesh_internal.h"

#include "core/base.h" // ToWide

// ---- OCCT（仅本 .cpp 出现；头文件保持零 OCCT） ----
#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <chrono>
#include <fstream>
#include <sstream>

namespace wp {

namespace {

f64 NowMs() {
    using namespace std::chrono;
    return duration_cast<duration<f64, std::milli>>(steady_clock::now().time_since_epoch()).count();
}

// UTF-8 路径 → 读整个文件进内存（MSVC 的 ifstream 接受宽字符路径）
bool ReadFileBytes(const std::string& utf8Path, std::string& out, std::string& err) {
    std::ifstream f(ToWide(utf8Path).c_str(), std::ios::binary);
    if (!f) {
        err = "打不开文件（路径或权限）：" + utf8Path;
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    if (out.empty()) {
        err = "文件内容为空：" + utf8Path;
        return false;
    }
    return true;
}

} // namespace

TriMesh MeshShape(const TopoDS_Shape& shape, f32 deflectionMM, f32 angularDeg,
                  i32* faceCount, i32* edgeCount) {
    TriMesh mesh;
    if (faceCount) *faceCount = 0;
    if (edgeCount) *edgeCount = 0;
    if (shape.IsNull()) {
        mesh.ok = false;
        mesh.error = "shape 为空";
        return mesh;
    }

    // ---- 三角化（并行；弦高+角度双约束） ----
    BRepMesh_IncrementalMesh mesher(shape, static_cast<double>(deflectionMM), false,
                                    static_cast<double>(angularDeg), true);
    (void)mesher;

    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull()) continue;
        if (faceCount) ++(*faceCount);

        const gp_Trsf trsf = loc.Transformation();
        const bool identity = loc.IsIdentity();
        auto nodeToWorld = [&](int i1based) -> Vec3f {
            gp_Pnt p = tri->Node(i1based);
            if (!identity) p = p.Transformed(trsf);
            return { static_cast<f32>(p.X()), static_cast<f32>(p.Y()), static_cast<f32>(p.Z()) };
        };

        const bool reversed = (face.Orientation() == TopAbs_REVERSED);
        const int nTri = tri->NbTriangles();
        const u32 base = static_cast<u32>(mesh.vertices.size());
        for (int i = 1; i <= nTri; ++i) {
            const Poly_Triangle t = tri->Triangle(i);
            int a = 0, b = 0, c = 0;
            t.Get(a, b, c);
            // 内侧朝外：REVERSED 面交换绕向，保证法线一致（背面剔除/着色都依赖它）
            if (reversed) std::swap(b, c);
            mesh.vertices.push_back(nodeToWorld(a));
            mesh.vertices.push_back(nodeToWorld(b));
            mesh.vertices.push_back(nodeToWorld(c));
            mesh.indices.push_back(base + static_cast<u32>((i - 1) * 3 + 0));
            mesh.indices.push_back(base + static_cast<u32>((i - 1) * 3 + 1));
            mesh.indices.push_back(base + static_cast<u32>((i - 1) * 3 + 2));
        }
    }

    // ---- 棱线离散（机械件观感的关键；退化边/奇异边跳过） ----
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(ex.Current());
        if (BRep_Tool::Degenerated(edge)) continue;
        try {
            const BRepAdaptor_Curve curve(edge);
            const GCPnts_QuasiUniformDeflection disc(curve, static_cast<double>(deflectionMM));
            if (!disc.IsDone() || disc.NbPoints() < 2) continue;
            std::vector<Vec3f> pl;
            pl.reserve(static_cast<size_t>(disc.NbPoints()));
            for (int i = 1; i <= disc.NbPoints(); ++i) {
                const gp_Pnt p = disc.Value(i);
                pl.push_back({ static_cast<f32>(p.X()), static_cast<f32>(p.Y()), static_cast<f32>(p.Z()) });
            }
            mesh.polylines.push_back(std::move(pl));
            if (edgeCount) ++(*edgeCount);
        } catch (const Standard_Failure&) {
            // 个别奇异边离散失败不致命：跳过
        }
    }
    mesh.ok = true;
    return mesh;
}

StepLoadResult LoadStepMesh(const std::string& utf8Path, f32 deflectionMM, f32 angularDeg) {
    StepLoadResult r;
    const f64 t0 = NowMs();

    // ---- 1) 读文件进内存（绕开 OCCT 不吃宽字符路径） ----
    std::string bytes;
    if (!ReadFileBytes(utf8Path, bytes, r.error)) {
        r.mesh.ok = false;
        r.mesh.error = r.error;
        return r;
    }
    std::istringstream stream(bytes);

    STEPControl_Reader reader;
    const IFSelect_ReturnStatus st = reader.ReadStream(utf8Path.c_str(), stream);
    if (st != IFSelect_RetDone) {
        r.error = "STEP 解析失败（不是合法的 ISO-10303-21 文件？）：" + utf8Path;
        r.mesh.ok = false;
        r.mesh.error = r.error;
        return r;
    }
    r.loadMs = static_cast<f32>(NowMs() - t0);

    // ---- 2) 传输所有根（装配体的每个根实体） ----
    const int nRoots = reader.NbRootsForTransfer();
    if (nRoots <= 0) {
        r.error = "STEP 里没有可转换的实体";
        r.mesh.ok = false;
        r.mesh.error = r.error;
        return r;
    }
    for (int i = 1; i <= nRoots; ++i) reader.TransferRoot(i);
    TopoDS_Shape shape = reader.OneShape();
    if (shape.IsNull()) {
        r.error = "STEP 传输后为空（只有不支持的实体类型？）";
        r.mesh.ok = false;
        r.mesh.error = r.error;
        return r;
    }
    {
        int solids = 0;
        for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) ++solids;
        r.solids = solids;
    }

    // ---- 3) 三角化 + 收集 ----
    const f64 tm0 = NowMs();
    r.mesh = MeshShape(shape, deflectionMM, angularDeg, &r.faces, &r.edges);
    r.meshMs = static_cast<f32>(NowMs() - tm0);
    r.deflection = deflectionMM;
    r.ok = r.mesh.ok;
    r.error = r.ok ? std::string() : r.mesh.error;
    return r;
}

} // namespace wp
