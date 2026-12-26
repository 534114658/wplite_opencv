// Vision Demo（WpfLite 版）：左栏导航 / 图像区 / 参数栏 / 耗时状态栏。
//
// 当前已接入：打开图片、测速、灰度化、Canny、卡尺抓边 / 抓圆 / 抓顶点。
// 抓边 / 抓圆 / 抓顶点算法在 src/opencv/vision_measure.*
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "opencv/basic_ops.h"
#include "opencv/image_io.h"
#include "opencv/mat_image.h"
#include "opencv/vision_measure.h"
#include "ui/controls/button.h"
#include "ui/controls/combo_box.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/image_view.h"
#include "ui/controls/roi_image_box.h"
#include "ui/controls/slider.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/element.h"

#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <cstdio>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

// ---------------- ViewModel ----------------
class VisionViewModel : public wp::Object {
public:
    VisionViewModel() {
        SubscribeChanged([this](const std::string& name) {
            if (name == "page") UpdatePageMeta();
        });
        UpdatePageMeta();
    }

    wp::i32 page = 0;
    wp::f32 cannyLow = 50.0f;
    wp::f32 cannyHigh = 150.0f;
    wp::i32 repeats = 10;
    wp::f32 scanInterval = 10.0f;
    wp::f32 edgeStrength = 20.0f;
    wp::i32 smoothRadius = 1;
    wp::f32 circleInner = 0.35f;
    wp::f32 circleOuter = 0.85f;
    wp::f32 angleStep = 2.0f;

    // 抓圆页参数：参数直接喂算法，不经过"半径比例"换算，
    // 因为圆弧 ROI 本身就带了内外径）
    wp::i32 circleStrength = 15;
    wp::i32 circlePolarity = 0;  // 0=任意 1=暗→亮 2=亮→暗
    wp::i32 circleDirection = 0; // 0=内→外 1=外→内
    wp::f32 circleStep = 2.0f;   // 相邻扫描线角度间隔
    bool circleRansac = true;
    std::string circleResult = "— 未运行 —";

    wp::f32 brushRadius = 15.0f;

    // 参数分组显隐（按页切换）
    bool showScan = false;
    bool showCanny = false;
    bool showCircle = false;
    bool showEdge = false;
    bool showBrush = false;
    bool showPerf = true;

    std::string title;
    std::string desc;
    std::string info = "未打开图片";
    std::string status = "点「打开图片」载入一张图（Ctrl+O 后续支持）";

    // 页面切换后的钩子（应用层用它做"进入某页自动跑一次"）
    std::function<void()> onPageChanged;

    // 画笔分组显隐由工具条驱动（不是按页），所以单独开一个入口
    void SetShowBrush(bool v) {
        if (showBrush == v) return;
        showBrush = v;
        OnPropertyChanged("showBrush");
    }

    WP_OBJECT_BODY(VisionViewModel)

private:
    void UpdatePageMeta() {
        const int p = static_cast<int>(page);
        showPerf = (p <= 2);
        showCanny = (p == 2);
        showScan = (p == 5); // 扫描间隔/平滑半径只属于抓顶点页（抓圆页有自己的参数组）
        showCircle = (p == 4);
        showEdge = (p == 3);

        switch (p) {
        case 0:
            title = "测速";
            desc = "clone 一遍作为基准，衡量内存带宽成本";
            break;
        case 1:
            title = "灰度化";
            desc = "BGR → GRAY，单通道输出";
            break;
        case 2:
            title = "Canny 抓边";
            desc = "先用低/高双阈值检测边缘，再找轮廓";
            break;
        case 3:
            title = "卡尺抓边";
            desc = "ROI 内平行扫描 → 亚像素边缘 → 拟合直线";
            break;
        case 4:
            title = "抓圆";
            desc = "ROI 中心为圆心，环形径向扫描 → 圆拟合";
            break;
        case 5:
            title = "抓顶点";
            desc = "平行扫描取首个边缘，找最靠近起始边的点";
            break;
        default:
            title = "未知页";
            desc = "";
            break;
        }
        OnPropertyChanged("title");
        OnPropertyChanged("desc");
        OnPropertyChanged("showScan");
        OnPropertyChanged("showCanny");
        OnPropertyChanged("showCircle");
        OnPropertyChanged("showEdge");
        OnPropertyChanged("showBrush");
        OnPropertyChanged("showPerf");
        if (onPageChanged) onPageChanged();
    }
};

WP_TYPE_BEGIN(VisionViewModel, "VisionViewModel", wp::Object)
    WP_PROP(ti, VisionViewModel, "page", page, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "cannyLow", cannyLow, wp::Value::From(50.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "cannyHigh", cannyHigh, wp::Value::From(150.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "repeats", repeats, wp::Value::From(wp::i32{ 10 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "scanInterval", scanInterval, wp::Value::From(10.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "edgeStrength", edgeStrength, wp::Value::From(20.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "smoothRadius", smoothRadius, wp::Value::From(wp::i32{ 1 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleInner", circleInner, wp::Value::From(0.35f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleOuter", circleOuter, wp::Value::From(0.85f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "angleStep", angleStep, wp::Value::From(2.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleStrength", circleStrength, wp::Value::From(wp::i32{ 15 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circlePolarity", circlePolarity, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleDirection", circleDirection, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleStep", circleStep, wp::Value::From(2.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleRansac", circleRansac, wp::Value::From(true), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "circleResult", circleResult, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "brushRadius", brushRadius, wp::Value::From(15.0f), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showScan", showScan, wp::Value::From(false), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showCanny", showCanny, wp::Value::From(false), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showCircle", showCircle, wp::Value::From(false), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showEdge", showEdge, wp::Value::From(false), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showBrush", showBrush, wp::Value::From(false), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "showPerf", showPerf, wp::Value::From(true), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "title", title, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "desc", desc, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "info", info, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, VisionViewModel, "status", status, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

namespace {

// ---------------- 文件对话框 ----------------
std::string OpenImageDialog(HWND owner) {
    std::string result;

    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return result;
    }

    const COMDLG_FILTERSPEC filters[] = {
        { L"图片文件", L"*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.webp" },
        { L"所有文件", L"*.*" },
    };
    dialog->SetFileTypes(2, filters);
    dialog->SetTitle(L"打开图片");

    if (SUCCEEDED(dialog->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                result = wp::ToUtf8(path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    return result;
}

#include "vision_demo_layout_xml.h" // 布局编译期内嵌（CMake 生成），不依赖外部文件

// 应用状态（算法输入、当前视图）
struct App {
    VisionViewModel vm;
    cv::Mat original;
    cv::Mat grayCache; // original 的灰度版，避免每次重算都转换
    std::string fileName;
    wp::RoiImageBox* view = nullptr;
    wp::Element* root = nullptr; // 用于弹出浮层菜单
    bool updating = false;       // 防止 onRoisChanged 重入
    int activeTool = 0;          // 当前 ROI 工具（RoiTool 枚举值，见 SelectTool）

    wp::vision::EdgeResult edgeResult;
    wp::vision::CircleResult circleResult;
    wp::vision::VertexResult vertexResult;
};

void ShowMat(App& app, const cv::Mat& mat, bool resetView = true) {
    if (!app.view || mat.empty()) return;
    auto bd = wp::MatToBgra(mat);
    if (!bd.Valid()) {
        wp::LogInfo("[vision] MatToBgra 失败");
        return;
    }
    app.view->SetPixels(std::move(bd.pixels), bd.width, bd.height, resetView);
}

// 把 ViewModel 的数据同步到界面（失败/成功都提示）
void SetStatus(App& app, const std::string& s) {
    app.vm.status = s;
    app.vm.OnPropertyChanged("status");
}

void SetInfo(App& app, const std::string& s) {
    app.vm.info = s;
    app.vm.OnPropertyChanged("info");
}

// 工具条切换。
// 按钮显示顺序：Move, Point, Polyline, Polygon, RotatedRect, Arc, Brush, MagicWand
// 而 RoiTool 枚举值是：     0     1      2         6        3          4     5       7
// 所以按钮索引要映射成 RoiTool 值，不能直接用。
void SelectTool(App& app, int buttonIndex) {
    static const int kToolOf[8] = { 0, 1, 2, 6, 3, 4, 5, 7 };
    static const char* kNames[8] = { "平移", "点", "折线", "多边形", "旋转矩形", "圆弧", "画笔", "魔棒" };

    const int tool = (buttonIndex >= 0 && buttonIndex < 8) ? kToolOf[buttonIndex] : 0;
    app.activeTool = tool;

    // 互斥选中态
    if (app.root) {
        for (int t = 0; t < 8; ++t) {
            const std::string id = "tool" + std::to_string(t);
            if (auto* b = dynamic_cast<wp::Button*>(app.root->FindById(id.c_str()))) {
                const bool sel = (t == buttonIndex);
                if (b->selected != sel) {
                    b->selected = sel;
                    b->InvalidateVisual();
                }
            }
        }
    }

    if (app.view) {
        app.view->FinishDrawing(); // 切工具前先把没画完的折线收尾，否则会继续往旧折线上加点
        app.view->tool = tool;
        app.view->brushRadius = std::max(1.0f, app.vm.brushRadius); // 切工具时同步一次笔刷半径
        // 平移工具下不接管左键拖拽 → RoiImageBox 自己退化成"拖拽平移视图"
        app.view->editable = (tool != 0);
    }
    app.vm.SetShowBrush(tool == 5); // 笔刷半径滑杆只在画笔工具下展开

    switch (tool) {
    case 0:
        SetStatus(app, "工具：平移（拖拽移动视图，滚轮缩放）");
        break;
    case 1:
        SetStatus(app, "工具：点（单击图中任意位置放置一个点 ROI）");
        break;
    case 2:
        SetStatus(app, "工具：折线（连续单击加点，双击或 Enter 结束）");
        break;
    case 6:
        SetStatus(app, "工具：多边形（连续单击加点，双击或 Enter 封闭）");
        break;
    case 3:
        SetStatus(app, "工具：旋转矩形（在图中拖画 ROI，拖动句柄缩放/旋转）");
        break;
    case 4:
        SetStatus(app, "工具：圆弧（按下定圆心，拖动定外径；选中后拖 4 个手柄改内外径/起止角）");
        break;
    case 5:
        SetStatus(app, "工具：画笔（左键涂抹，右键擦除；掩膜可取出来喂算法）");
        break;
    case 7:
        SetStatus(app, "工具：魔棒（左键加正样本点，右键加负样本点）");
        break;
    default:
        SetStatus(app, std::string("工具：") + kNames[buttonIndex] + "（该工具尚未实现，算法页仍可用旋转矩形 ROI）");
        break;
    }
}

void LoadFile(App& app, const std::string& path) {
    if (path.empty()) return;

    // 必须走 wp::Imread：cv::imread 在 Windows 上按 ANSI 解释路径，
    // 中文/日文目录名会直接失败（返回空 Mat），报错只说"打不开"，看不出是编码问题。
    const cv::Mat mat = wp::Imread(path, cv::IMREAD_UNCHANGED);
    if (mat.empty()) {
        SetStatus(app, "打开失败：" + path);
        return;
    }

    app.original = mat;
    app.grayCache.release();                                             // 换图，灰度缓存作废
    // 文件名要经 UTF-16 转一圈：path::string() 在 Windows 上会按 ANSI 转，
    // C++20 的 u8string() 又返回 char8_t，干脆统一走 WideToUtf8
    app.fileName = wp::WideToUtf8(std::filesystem::path(wp::Utf8ToWide(path)).filename().wstring());

    ShowMat(app, mat);

    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s  %dx%d  %dch", app.fileName.c_str(), mat.cols, mat.rows, mat.channels());
    SetInfo(app, buf);
    SetStatus(app, "已载入，点「执行」运行当前页算法");
    wp::LogInfo("[vision] 已载入 %s (%dx%d)", path.c_str(), mat.cols, mat.rows);
}

void RunEdgePage(App& app, bool allowCreateRoi = false); // 定义在下面
void RunCirclePage(App& app, bool allowCreateRoi = false);
void RunVertexPage(App& app, bool allowCreateRoi = false);

void RunCurrentPage(App& app) {
    if (app.original.empty()) {
        SetStatus(app, "先打开一张图片");
        return;
    }

    switch (static_cast<int>(app.vm.page)) {
    case 3:
        RunEdgePage(app, true);
        return;
    case 4:
        RunCirclePage(app, true);
        return;
    case 5:
        RunVertexPage(app, true);
        return;
    default:
        break;
    }

    const int repeats = static_cast<int>(app.vm.repeats);
    char buf[256];

    switch (static_cast<int>(app.vm.page)) {
    case 1: {
        auto r = wp::ToGray(app.original, repeats);
        if (!r.ok) {
            SetStatus(app, "灰度化失败");
            return;
        }
        ShowMat(app, r.mat);
        std::snprintf(buf, sizeof(buf), "灰度化完成 · %.3f ms/次（%d 次平均）", r.ms, repeats);
        break;
    }
    case 2: {
        auto r = wp::CannyEdges(app.original, app.vm.cannyLow, app.vm.cannyHigh, repeats);
        if (!r.ok) {
            SetStatus(app, "Canny 失败");
            return;
        }
        ShowMat(app, r.mat);
        std::snprintf(buf, sizeof(buf), "Canny(%.0f, %.0f) 完成 · %.3f ms/次（%d 次平均）", app.vm.cannyLow,
                      app.vm.cannyHigh, r.ms, repeats);
        break;
    }
    default: {
        auto r = wp::BenchCopy(app.original, repeats);
        if (!r.ok) {
            SetStatus(app, "测速失败");
            return;
        }
        ShowMat(app, r.mat);
        std::snprintf(buf, sizeof(buf), "基准拷贝 · %.3f ms/次（%d 次平均）", r.ms, repeats);
        break;
    }
    }

    SetStatus(app, buf);
    wp::LogInfo("[vision] %s", buf);
}

// 按 id 取控件（找不到返回 nullptr）
template <typename T> T* Find(App& app, const char* id) {
    return app.root ? dynamic_cast<T*>(app.root->FindById(id)) : nullptr;
}

void SetText(App& app, const char* id, const std::string& s) {
    if (auto* tb = Find<wp::TextBlock>(app, id)) {
        tb->text = s;
        tb->InvalidateVisual();
    }
}

// 结果卡片（"边缘点 / 边线 / P1 P2 / 角度 长度"）
void ShowEdgeDetail(App& app) {
    const auto& r = app.edgeResult;

    char l1[160];
    std::snprintf(l1, sizeof(l1), "边缘点：%zu 个     边线：%zu 条", r.points.size(), r.lines.size());
    SetText(app, "resLine1", l1);

    if (r.lines.empty() || r.segments.empty()) {
        SetText(app, "resLine2", "");
        SetText(app, "resLine3", "");
        SetText(app, "resLine4", r.message);
        return;
    }

    const auto& seg = r.segments[0];
    const float dx = seg.second.x - seg.first.x;
    const float dy = seg.second.y - seg.first.y;
    const float len = std::sqrt(dx * dx + dy * dy);

    float angle = std::atan2(dy, dx) * 180.0f / 3.14159265f;
    while (angle <= -90.0f) angle += 180.0f;
    while (angle > 90.0f) angle -= 180.0f;

    const size_t count = r.groups.empty() ? r.points.size() : r.groups[0].size();
    float mag = 0.0f;
    for (const auto& p : r.points) mag += p.magnitude;
    if (!r.points.empty()) mag /= static_cast<float>(r.points.size());

    char l2[192];
    std::snprintf(l2, sizeof(l2), "边1：%zu 点  强度 %.1f", count, static_cast<double>(mag));
    SetText(app, "resLine2", l2);

    // 稳健拟合统计（RANSAC 内点 / 剔除的歪点）
    if (!r.outlierCounts.empty() && r.outlierCounts[0] > 0) {
        char l5[192];
        std::snprintf(l5, sizeof(l5), "  稳健拟合：用 %d 点，剔除歪点 %d 个", r.inlierCounts[0],
                      r.outlierCounts[0]);
        SetText(app, "resLine5", l5);
    } else {
        SetText(app, "resLine5", "");
    }

    char l3[256];
    std::snprintf(l3, sizeof(l3), "P1 (%.0f,%.0f)   P2 (%.0f,%.0f)", static_cast<double>(seg.first.x),
                  static_cast<double>(seg.first.y), static_cast<double>(seg.second.x),
                  static_cast<double>(seg.second.y));
    SetText(app, "resLine3", l3);

    char l4[192];
    std::snprintf(l4, sizeof(l4), "角度 %.2f°   长度 %.1fpx", static_cast<double>(angle),
                  static_cast<double>(len));
    SetText(app, "resLine4", l4);
}

// 卡尺抓边：参数从控件读
void RunEdgePage(App& app, bool allowCreateRoi) {
    if (app.original.empty() || !app.view) {
        SetStatus(app, "先打开一张图片");
        return;
    }
    if (app.updating) return; // onRoisChanged 重入保护
    app.updating = true;

    // 卡尺要求单通道灰度（缓存，避免拖动 ROI 时反复转换）
    if (app.grayCache.empty()) {
        if (app.original.channels() == 1) {
            app.grayCache = app.original;
        } else if (app.original.channels() == 4) {
            cv::cvtColor(app.original, app.grayCache, cv::COLOR_BGRA2GRAY);
        } else {
            cv::cvtColor(app.original, app.grayCache, cv::COLOR_BGR2GRAY);
        }
    }

    // 没有 ROI 时：只有"进入页面/点执行"才自动建一个，
    // 否则会让"清除 ROI"这个操作立刻失效（清完又被重建）
    if (app.view->GetRois().empty()) {
        if (!allowCreateRoi) {
            app.edgeResult = wp::vision::EdgeResult{};
            app.updating = false;
            ShowEdgeDetail(app);
            return;
        }
        const cv::Size sz = app.grayCache.size();
        wp::RoiRect r;
        r.center = wp::Point{ static_cast<wp::f32>(sz.width) * 0.5f, static_cast<wp::f32>(sz.height) * 0.5f };
        r.size = wp::Size{ static_cast<wp::f32>(sz.width) * 0.7f, static_cast<wp::f32>(sz.height) * 0.7f };
        r.angleDeg = 0.0f;
        app.view->AddRoi(r); // 内部会回调进来，但 updating 已置位，递归被挡掉
    }

    // 取选中的 ROI（没选中就取最后一个）
    const auto rois = app.view->GetRois();
    const int idx =
        app.view->SelectedIndex() >= 0 ? app.view->SelectedIndex() : static_cast<int>(rois.size()) - 1;
    const wp::RoiRect& rr = rois[static_cast<size_t>(idx)];

    const cv::RotatedRect roi(cv::Point2f(rr.center.x, rr.center.y), cv::Size2f(rr.size.w, rr.size.h), rr.angleDeg);

    // 参数取自控件（方向 / 边缘选择 / 第几条边 / 间隔 / 强度 / 极性）
    wp::vision::EdgeParams params;
    params.smoothRadius = static_cast<int>(app.vm.smoothRadius);

    if (auto* c = Find<wp::ComboBox>(app, "cmbDir")) {
        params.direction = static_cast<wp::vision::ScanDirection>(std::clamp(c->selectedIndex, 0, 3));
    }
    if (auto* c = Find<wp::ComboBox>(app, "cmbSelect")) {
        params.allEdges = (c->selectedIndex == 1); // 0=第一条边  1=全部
    }
    if (auto* t = Find<wp::TextBox>(app, "txtEdgeIndex")) {
        params.edgeIndex = std::max(1, std::atoi(t->text.c_str()));
    }
    if (auto* s = Find<wp::Slider>(app, "sldInterval")) {
        params.scanInterval = std::max(0.5f, s->value);
    }
    if (auto* s = Find<wp::Slider>(app, "sldStrength")) {
        params.edgeStrength = std::max(0.5f, s->value);
    }
    if (auto* c = Find<wp::ComboBox>(app, "cmbPolarity")) {
        params.polarity = static_cast<wp::vision::Polarity>(std::clamp(c->selectedIndex, 0, 2));
    }

    const auto t0 = std::chrono::steady_clock::now();
    app.edgeResult = wp::vision::FindEdge(app.grayCache, roi, params);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // 不重置视图：拖动 ROI 时要保持缩放/平移
    ShowMat(app, app.grayCache, false);
    ShowEdgeDetail(app);

    char buf[256];
    std::snprintf(buf, sizeof(buf), "卡尺抓边 · %zu 点 / %zu 组 · %.2f ms  (ROI %.0fx%.0f %.0f°)",
                  app.edgeResult.points.size(), app.edgeResult.lines.size(), ms,
                  static_cast<double>(rr.size.w), static_cast<double>(rr.size.h),
                  static_cast<double>(rr.angleDeg));
    SetStatus(app, buf);
    app.updating = false;
}

// 灰度缓存（只转一次，拖动 ROI 时不再重复转换）
bool EnsureGray(App& app) {
    if (!app.grayCache.empty()) return true;
    if (app.original.empty()) return false;

    if (app.original.channels() == 1) {
        app.grayCache = app.original;
    } else if (app.original.channels() == 4) {
        cv::cvtColor(app.original, app.grayCache, cv::COLOR_BGRA2GRAY);
    } else {
        cv::cvtColor(app.original, app.grayCache, cv::COLOR_BGR2GRAY);
    }
    return !app.grayCache.empty();
}

// 没有 ROI 时按需建一个（中心 70%）
bool EnsureRoi(App& app, bool allowCreate) {
    if (!app.view) return false;
    // 任意形状（矩形/圆弧/折线…）都算有 ROI；抓圆页会优先挑圆弧
    if (!app.view->Shapes().empty()) return true;
    if (!allowCreate) return false;

    const cv::Size sz = app.grayCache.size();
    wp::RoiRect r;
    r.center = wp::Point{ static_cast<wp::f32>(sz.width) * 0.5f, static_cast<wp::f32>(sz.height) * 0.5f };
    r.size = wp::Size{ static_cast<wp::f32>(sz.width) * 0.7f, static_cast<wp::f32>(sz.height) * 0.7f };
    r.angleDeg = 0.0f;
    app.view->AddRoi(r); // 内部会回调进来，但 updating 已置位，递归被挡掉
    return true;
}

// 取当前可用的圆弧 ROI：选中的圆弧优先，否则取最后一个圆弧。
// 抓圆页用它直接提供 center/inner/outer/start/end，比"矩形推算"精确。
bool CurrentArc(const App& app, wp::RoiArcData& out) {
    if (!app.view) return false;
    const auto& shapes = app.view->Shapes();
    if (shapes.empty()) return false;

    const int sel = app.view->SelectedIndex();
    if (sel >= 0 && sel < static_cast<int>(shapes.size())) {
        if (const wp::RoiArcData* a = shapes[static_cast<size_t>(sel)].AsArc()) {
            out = *a;
            return true;
        }
    }
    for (auto it = shapes.rbegin(); it != shapes.rend(); ++it) {
        if (const wp::RoiArcData* a = it->AsArc()) {
            out = *a;
            return true;
        }
    }
    return false;
}

// 取当前操作的 ROI：选中优先，否则最后一个。
// 按值返回（GetRois() 现在返回 vector 拷贝，返回指针会悬垂）。
bool CurrentRoi(const App& app, wp::RoiRect& out) {
    if (!app.view) return false;
    const auto rois = app.view->GetRois();
    if (rois.empty()) return false;
    const int idx =
        app.view->SelectedIndex() >= 0 ? app.view->SelectedIndex() : static_cast<int>(rois.size()) - 1;
    out = rois[static_cast<size_t>(idx)];
    return true;
}

void RunCirclePage(App& app, bool allowCreateRoi) {
    if (app.original.empty() || !app.view) {
        SetStatus(app, "先打开一张图片");
        return;
    }
    if (app.updating) return;
    app.updating = true;

    if (!EnsureGray(app) || !EnsureRoi(app, allowCreateRoi)) {
        app.circleResult = wp::vision::CircleResult{};
        app.updating = false;
        if (!allowCreateRoi) SetStatus(app, "无 ROI");
        return;
    }

    wp::vision::CircleParams cp;

    // 优先用圆弧 ROI：它直接提供 center / inner / outer / start / end，
    // 不用再从矩形"短边一半 × 比例"反推——那是没有圆弧工具时的近似。
    wp::RoiArcData arcBuf;
    if (CurrentArc(app, arcBuf)) {
        cp.center = cv::Point2f(arcBuf.center.x, arcBuf.center.y);
        cp.innerRadius = std::max(1.0f, arcBuf.innerRadius);
        cp.outerRadius = std::max(cp.innerRadius + 1.0f, arcBuf.outerRadius);
        cp.startAngleDeg = arcBuf.startAngleDeg;
        cp.endAngleDeg = arcBuf.startAngleDeg + arcBuf.SpanDeg();
    } else {
        wp::RoiRect roiBuf;
        if (!CurrentRoi(app, roiBuf)) {
            app.updating = false;
            return;
        }
        // 回退：没有圆弧时，用矩形 ROI 的中心 + 短边一半作半径基准
        cp.center = cv::Point2f(roiBuf.center.x, roiBuf.center.y);
        const wp::f32 halfMin = std::min(roiBuf.size.w, roiBuf.size.h) * 0.5f;
        const wp::f32 outerRatio = std::max(0.12f, app.vm.circleOuter);
        const wp::f32 innerRatio = std::min(app.vm.circleInner, outerRatio - 0.05f);
        cp.outerRadius = halfMin * outerRatio;
        cp.innerRadius = std::max(1.0f, halfMin * innerRatio);
    }

    cp.angleStepDeg = std::max(0.1f, app.vm.circleStep);
    cp.edgeStrength = static_cast<float>(app.vm.circleStrength);
    cp.smoothRadius = static_cast<int>(app.vm.smoothRadius);
    // 极性：0=任意 1=暗→亮 2=亮→暗（顺序与 XAML 下拉一致）
    switch (static_cast<int>(app.vm.circlePolarity)) {
    case 1:
        cp.polarity = wp::vision::Polarity::DarkToLight;
        break;
    case 2:
        cp.polarity = wp::vision::Polarity::LightToDark;
        break;
    default:
        cp.polarity = wp::vision::Polarity::Any;
        break;
    }
    // 扫描方向：0=内→外（抓最内侧圆）1=外→内（抓最外侧圆）
    cp.outsideIn = (app.vm.circleDirection == 1);
    cp.useRansac = app.vm.circleRansac;

    const auto t0 = std::chrono::steady_clock::now();
    app.circleResult = wp::vision::FindCircle(app.grayCache, cp);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // 结果区文字（CircleResult 格式）
    {
        const auto& r = app.circleResult;
        char txt[512];
        if (r.ok) {
            const float span = cp.endAngleDeg - cp.startAngleDeg;
            std::snprintf(txt, sizeof(txt),
                          "圆心 (%.2f, %.2f)\n半径 %.2f px\n实际扫描 %.0f° ~ %.0f° (跨度 %.0f°)\n边缘点 %zu 个",
                          static_cast<double>(r.center.x), static_cast<double>(r.center.y),
                          static_cast<double>(r.radius), static_cast<double>(cp.startAngleDeg),
                          static_cast<double>(cp.endAngleDeg), static_cast<double>(span), r.points.size());

            // 残差：每个边缘点到拟合圆的距离偏差
            if (!r.points.empty()) {
                double sumDev = 0.0, maxDev = 0.0;
                for (const auto& p : r.points) {
                    const double dx = static_cast<double>(p.pt.x) - static_cast<double>(r.center.x);
                    const double dy = static_cast<double>(p.pt.y) - static_cast<double>(r.center.y);
                    const double d = std::sqrt(dx * dx + dy * dy);
                    const double dev = std::fabs(d - static_cast<double>(r.radius));
                    sumDev += dev;
                    if (dev > maxDev) maxDev = dev;
                }
                const size_t n = r.points.size();
                char tail[96];
                std::snprintf(tail, sizeof(tail), "\n残差: avg %.3fpx  max %.3fpx", sumDev / static_cast<double>(n),
                              maxDev);
                std::strncat(txt, tail, sizeof(txt) - std::strlen(txt) - 1);
            }
        } else {
            std::snprintf(txt, sizeof(txt), "— 未运行 —\n%s", r.message.c_str());
        }
        app.vm.circleResult = txt;
        app.vm.OnPropertyChanged("circleResult");
    }

    ShowMat(app, app.grayCache, false);

    char buf[256];
    if (app.circleResult.ok) {
        std::snprintf(buf, sizeof(buf), "抓圆 · 圆心 (%.1f, %.1f) r=%.2f · %zu 点 · %.2f ms",
                      static_cast<double>(app.circleResult.center.x), static_cast<double>(app.circleResult.center.y),
                      static_cast<double>(app.circleResult.radius), app.circleResult.points.size(), ms);
    } else {
        std::snprintf(buf, sizeof(buf), "抓圆失败：%s", app.circleResult.message.c_str());
    }
    SetStatus(app, buf);
    app.updating = false;
}

void RunVertexPage(App& app, bool allowCreateRoi) {
    if (app.original.empty() || !app.view) {
        SetStatus(app, "先打开一张图片");
        return;
    }
    if (app.updating) return;
    app.updating = true;

    if (!EnsureGray(app) || !EnsureRoi(app, allowCreateRoi)) {
        app.vertexResult = wp::vision::VertexResult{};
        app.updating = false;
        if (!allowCreateRoi) SetStatus(app, "无 ROI");
        return;
    }

    wp::RoiRect roiBuf2;
    if (!CurrentRoi(app, roiBuf2)) {
        app.updating = false;
        return;
    }
    const wp::RoiRect* rr = &roiBuf2;

    const cv::RotatedRect roi(cv::Point2f(rr->center.x, rr->center.y), cv::Size2f(rr->size.w, rr->size.h),
                              rr->angleDeg);

    wp::vision::EdgeParams params;
    params.direction = wp::vision::ScanDirection::LeftToRight;
    params.scanInterval = app.vm.scanInterval;
    params.edgeStrength = app.vm.edgeStrength;
    params.smoothRadius = static_cast<int>(app.vm.smoothRadius);
    params.allEdges = false; // 顶点只看每条扫描线的第一个边缘

    const auto t0 = std::chrono::steady_clock::now();
    app.vertexResult = wp::vision::FindVertex(app.grayCache, roi, params);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    ShowMat(app, app.grayCache, false);

    char buf[256];
    if (app.vertexResult.ok) {
        std::snprintf(buf, sizeof(buf), "抓顶点 · (%.0f, %.0f) 强度 %.1f · %zu 线 · %.2f ms",
                      static_cast<double>(app.vertexResult.pt.x), static_cast<double>(app.vertexResult.pt.y),
                      static_cast<double>(app.vertexResult.magnitude), app.vertexResult.points.size(), ms);
    } else {
        std::snprintf(buf, sizeof(buf), "抓顶点失败：%s", app.vertexResult.message.c_str());
    }
    SetStatus(app, buf);
    app.updating = false;
}

// ---------------- 算法自测（--selftest）----------------
// 合成一张已知几何的图，验证抓边/抓圆结果是否落在理论位置。
// 这类"可验证的输入"比在真实照片上肉眼看更可靠。
void RunSelfTest() {
    using namespace wp;

    // 500x400 黑底，白色方块 [200,300) x [150,250)
    cv::Mat img(400, 500, CV_8UC1, cv::Scalar(0));
    cv::rectangle(img, cv::Rect(200, 150, 100, 100), cv::Scalar(255), cv::FILLED);

    vision::EdgeParams params;
    params.direction = vision::ScanDirection::LeftToRight;
    params.scanInterval = 5.0f;
    params.edgeStrength = 50.0f;
    params.smoothRadius = 1;
    params.allEdges = false; // 每条线只留第一条边 → 应得到方块左边界
    params.edgeIndex = 1;

    // ROI 中心 (250,200)，宽 160 高 120 → x∈[170,330]，y∈[140,260]
    const cv::RotatedRect roi(cv::Point2f(250.0f, 200.0f), cv::Size2f(160.0f, 120.0f), 0.0f);
    const auto r = vision::FindEdge(img, roi, params);

    if (!r.ok || r.segments.empty()) {
        LogInfo("[selftest] 抓边失败：%s", r.message.c_str());
    } else {
        // 期望：方块左边 x=200
        const cv::Point2f a = r.segments[0].first;
        const cv::Point2f b = r.segments[0].second;
        const float fittedX = 0.5f * (a.x + b.x);
        LogInfo("[selftest] 抓边：%zu 点，拟合线 x=%.2f (期望 200.00)，误差 %.2f px", r.points.size(),
                static_cast<double>(fittedX), static_cast<double>(std::fabs(fittedX - 200.0f)));
    }

    // 圆：画一个半径 60 的环，径向扫描应拟合回 r≈60
    cv::Mat img2(400, 400, CV_8UC1, cv::Scalar(0));
    cv::circle(img2, cv::Point(200, 200), 60, cv::Scalar(255), 2, cv::LINE_AA);

    vision::CircleParams cp;
    cp.center = cv::Point2f(200.0f, 200.0f);
    cp.innerRadius = 40.0f;
    cp.outerRadius = 80.0f;
    cp.edgeStrength = 20.0f;
    cp.angleStepDeg = 2.0f;
    cp.useRansac = true;

    const auto cr = vision::FindCircle(img2, cp);
    if (cr.ok) {
        LogInfo("[selftest] 抓圆：中心 (%.2f, %.2f) 半径 %.2f (期望 60.00)，误差 %.2f px",
                static_cast<double>(cr.center.x), static_cast<double>(cr.center.y), static_cast<double>(cr.radius),
                static_cast<double>(std::fabs(cr.radius - 60.0f)));
    } else {
        LogInfo("[selftest] 抓圆失败：%s", cr.message.c_str());
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)VisionViewModel::StaticType();

    // 自测模式：跑合成图用例，结果写日志后退出
    {
        const std::wstring cmd = GetCommandLineW();
        if (cmd.find(L"--selftest") != std::wstring::npos) {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            RunSelfTest();
            return 0;
        }
    }

    // 文件对话框需要 COM；宿主可能已经初始化过，RPC_E_CHANGED_MODE 无所谓
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // static 存储期不能按引用捕获，用裸指针
    static App app;
    App* const appPtr = &app;

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = visiondemo::kLayoutXml; // 编译期内嵌，零外部依赖

    options.onLayoutLoaded = [appPtr](wp::Element* root) {
        App& a = *appPtr;
        a.root = root;
        root->SetDataContext(&a.vm);
        a.view = dynamic_cast<wp::RoiImageBox*>(root->FindById("image"));
        if (a.view) {
            a.view->focusable = true; // 让 Delete 能删 ROI
            a.view->onRoisChanged = [appPtr]() {
                App& s = *appPtr;
                const int p = static_cast<int>(s.vm.page);
                if (p == 3) RunEdgePage(s, false);
                else if (p == 4) RunCirclePage(s, false);
                else if (p == 5) RunVertexPage(s, false);
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnOpen"))) {
            b->clickHandler = [appPtr]() {
                const std::string path = OpenImageDialog(nullptr);
                if (!path.empty()) LoadFile(*appPtr, path);
            };
        }
        // 「执行 / 运行抓边」两个按钮都跑当前页算法（按页显隐，但 id 绑定一次就够）
        for (const char* id : { "btnRun", "btnRunPerf" }) {
            if (auto* b = dynamic_cast<wp::Button*>(root->FindById(id))) {
                b->clickHandler = [appPtr]() { RunCurrentPage(*appPtr); };
            }
        }
        // 「清除 ROI」：和右键菜单同一个动作
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnClearRoi"))) {
            b->clickHandler = [appPtr]() {
                if (appPtr->view) {
                    appPtr->view->ClearRois();
                    SetStatus(*appPtr, "已清除 ROI");
                }
            };
        }
        // 「清除涂抹」：清空画笔掩膜
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnClearMask"))) {
            b->clickHandler = [appPtr]() {
                if (appPtr->view) {
                    appPtr->view->ClearBrushMask();
                    SetStatus(*appPtr, "已清除涂抹");
                }
            };
        }
        // 抓圆页的两个按钮：运行抓圆 / 清除 ROI
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnRunCircle"))) {
            b->clickHandler = [appPtr]() { RunCirclePage(*appPtr, false); };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnClearRoi2"))) {
            b->clickHandler = [appPtr]() {
                if (appPtr->view) {
                    appPtr->view->ClearRois();
                    appPtr->vm.circleResult = "— 未运行 —";
                    appPtr->vm.OnPropertyChanged("circleResult");
                    SetStatus(*appPtr, "已清除 ROI");
                }
            };
        }
        // 笔刷半径滑杆：VM（双向绑定）→ 画布控件。两者是两套属性，
        // 走 onValueChanged 显式同步，避免"滑杆动了但笔还是原来粗细"。
        if (auto* s = dynamic_cast<wp::Slider*>(root->FindById("sldBrushRadius"))) {
            if (appPtr->view) appPtr->view->brushRadius = std::max(1.0f, s->value);
            s->onValueChanged = [appPtr](wp::f32 v) {
                if (appPtr->view) appPtr->view->brushRadius = std::max(1.0f, v);
            };
        }

        // ---- 工具条：8 个 RoiTool，互斥选中 ----
        // 0=平移 1=点 2=折线 3=多边形 4=旋转矩形 5=圆弧 6=画笔 7=魔棒
        // 按钮顺序 ≠ RoiTool 枚举值，映射表在 SelectTool 里（kToolOf）
        for (int t = 0; t < 8; ++t) {
            const std::string id = "tool" + std::to_string(t);
            if (auto* b = dynamic_cast<wp::Button*>(root->FindById(id.c_str()))) {
                b->clickHandler = [appPtr, t]() { SelectTool(*appPtr, t); };
            }
        }
        // 启动时按 activeTool 同步一次按钮选中态与画布工具，
        // 避免"高亮在平移、实际是矩形"这种错位（XML 里的 selected 只是初值）
        SelectTool(*appPtr, 0);

        // 命令行给了图片：现在控件都在了，把它画上去
        if (!a.original.empty()) {
            ShowMat(a, a.original);
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s  %dx%d  %dch", a.fileName.c_str(), a.original.cols, a.original.rows,
                          a.original.channels());
            SetInfo(a, buf);
            SetStatus(a, "已载入，点「执行」运行当前页算法");
        }

        // 叠加层：按当前页画不同结果
        if (a.view) {
            a.view->drawOverlay = [appPtr](wp::Painter& p, const wp::ImageView& v) {
                App& s = *appPtr;
                if (!v.HasImage()) return;

                const wp::Color kPoint{ 1.00f, 0.27f, 0.23f, 1.00f };
                const wp::Color kLine{ 0.20f, 0.85f, 0.40f, 1.00f };
                const wp::Color kMark{ 1.00f, 0.80f, 0.20f, 1.00f };

                const int page = static_cast<int>(s.vm.page);

                if (page == 3) { // 卡尺：边缘点 + 拟合线
                    for (const auto& ep : s.edgeResult.points) {
                        p.FillCircle(v.ImageToScreen(wp::Point{ ep.pt.x, ep.pt.y }), 1.8f, kPoint);
                    }
                    for (const auto& seg : s.edgeResult.segments) {
                        if (seg.first == seg.second) continue;
                        p.StrokeLine(v.ImageToScreen(wp::Point{ seg.first.x, seg.first.y }),
                                     v.ImageToScreen(wp::Point{ seg.second.x, seg.second.y }), kLine, 2.0f);
                    }
                } else if (page == 4) { // 抓圆：拟合圆环 + 边缘点
                    for (const auto& ep : s.circleResult.points) {
                        p.FillCircle(v.ImageToScreen(wp::Point{ ep.pt.x, ep.pt.y }), 1.6f, kPoint);
                    }
                    if (s.circleResult.ok && s.circleResult.radius > 0.5f) {
                        // 用折线拼圆，不依赖是否有 StrokeCircle
                        constexpr int kSeg = 96;
                        const wp::f32 r = s.circleResult.radius;
                        const cv::Point2f c = s.circleResult.center;
                        wp::Point prev = v.ImageToScreen(wp::Point{ c.x + r, c.y });
                        for (int i = 1; i <= kSeg; ++i) {
                            const wp::f32 ang =
                                static_cast<wp::f32>(i) * 6.2831853f / static_cast<wp::f32>(kSeg);
                            const wp::Point cur =
                                v.ImageToScreen(wp::Point{ c.x + r * std::cos(ang), c.y + r * std::sin(ang) });
                            p.StrokeLine(prev, cur, kLine, 2.0f);
                            prev = cur;
                        }
                        const wp::Point cs = v.ImageToScreen(wp::Point{ c.x, c.y });
                        p.StrokeLine(wp::Point{ cs.x - 8.0f, cs.y }, wp::Point{ cs.x + 8.0f, cs.y }, kMark, 1.5f);
                        p.StrokeLine(wp::Point{ cs.x, cs.y - 8.0f }, wp::Point{ cs.x, cs.y + 8.0f }, kMark, 1.5f);
                    }
                } else if (page == 5) { // 抓顶点：每条线首点 + 顶点十字
                    for (const auto& ep : s.vertexResult.points) {
                        p.FillCircle(v.ImageToScreen(wp::Point{ ep.pt.x, ep.pt.y }), 1.6f, kPoint);
                    }
                    if (s.vertexResult.ok) {
                        const wp::Point vs = v.ImageToScreen(wp::Point{ s.vertexResult.pt.x, s.vertexResult.pt.y });
                        p.StrokeLine(wp::Point{ vs.x - 10.0f, vs.y }, wp::Point{ vs.x + 10.0f, vs.y }, kMark, 2.0f);
                        p.StrokeLine(wp::Point{ vs.x, vs.y - 10.0f }, wp::Point{ vs.x, vs.y + 10.0f }, kMark, 2.0f);
                    }
                }
            };
        }

        wp::LogInfo("[vision] 界面已加载（RoiImageBox %s）", a.view ? "找到" : "未找到");

        // 右键菜单：图片恢复 / 清除 ROI
        static wp::ContextMenu menu;
        menu.items = { { "图片恢复" }, { "清除 ROI" } }; // Item 是 aggregate：每项要嵌套大括号
        menu.onSelect = [appPtr](wp::i32 index) {
            App& s = *appPtr;
            if (index == 0) {
                if (!s.original.empty()) {
                    ShowMat(s, s.original);
                    s.grayCache.release(); // 换回原图，灰度缓存作废
                    s.edgeResult = wp::vision::EdgeResult{};
                    SetStatus(s, "已恢复原图");
                }
            } else if (index == 1) {
                if (s.view) s.view->ClearRois();
                s.edgeResult = wp::vision::EdgeResult{};
                SetStatus(s, "已清除 ROI");
            }
        };

        if (a.view) {
            a.view->rightClickHandler = [appPtr](wp::Point screenPos) {
                App& s = *appPtr;
                if (!s.view) return false;

                // 画笔 / 魔棒的右键已经在 RoiImageBox::OnRightMouseDown 里接管了
                // （按下即生效、可拖动），走到这里说明是"单击"语义：

                // 正在画折线/多边形：右键 = 结束绘制（不弹菜单）
                if (s.view->IsDrawing()) {
                    s.view->FinishDrawing();
                    return true;
                }

                if (s.original.empty()) return false;
                menu.Show(s.root, screenPos);
                return true;
            };

            // 绘制进度 → 状态栏。"正在画"和"画完了"必须有可见差别，
            // 否则按 Enter 后画面不变，用户会以为没结束、继续乱点。
            a.view->onDrawProgress = [appPtr](size_t n) {
                App& s = *appPtr;
                if (n == 0) {
                    SetStatus(s, "工具：折线/多边形（单击加点）");
                    return;
                }
                char buf[128];
                std::snprintf(buf, sizeof(buf), "绘制中：%zu 个顶点  ·  Enter 结束  ·  Backspace 撤销  ·  Esc 取消", n);
                SetStatus(s, buf);
            };
        }

        // 页面切到卡尺页时自动跑一次
        a.vm.onPageChanged = [appPtr]() {
            App& s = *appPtr;
            if (s.original.empty()) return;
            const int p = static_cast<int>(s.vm.page);
            if (p == 3) RunEdgePage(s, true);
            else if (p == 4) RunCirclePage(s, true);
            else if (p == 5) RunVertexPage(s, true);
        };

        // 命令行给了图片就直接显示
        if (!a.original.empty()) ShowMat(a, a.original);
    };

    // 命令行：可选传入图片路径
    std::wstring fileArg;
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg.rfind(L"--theme=", 0) == 0) {
                // 原来这里没接 --theme=：options.theme 一直是空，命令行指定主题无效
                options.theme = wp::WideToUtf8(arg.substr(8));
            } else if (arg.rfind(L"--", 0) != 0) {
                // 路径里可能有空格：命令行没加引号时会被拆成多段，拼回去
                if (!fileArg.empty()) fileArg += L' ';
                fileArg += arg;
            }
        }
        LocalFree(argv);
    }

    if (!fileArg.empty()) {
        const std::string path = wp::ToUtf8(fileArg);
        // 用 wp::Imread 而不是 cv::imread：后者在 Windows 上按 ANSI 解释路径，
        // 中文/日文目录名会静默返回空 Mat
        const cv::Mat mat = wp::Imread(path, cv::IMREAD_UNCHANGED);
        if (!mat.empty()) {
            app.original = mat;
            app.fileName = wp::WideToUtf8(std::filesystem::path(fileArg).filename().wstring());
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s  %dx%d  %dch", app.fileName.c_str(), mat.cols, mat.rows,
                          mat.channels());
            app.vm.info = buf;
            app.vm.status = "已载入，点「执行」运行当前页算法";
        } else {
            app.vm.status = "打开失败：" + path;
        }
    }

    return wp::RunApp(options);
}