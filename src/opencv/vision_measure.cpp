#include "opencv/vision_measure.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

namespace wp::vision {

namespace {

// 双线性采样；越界返回 false
inline bool SampleGray(const cv::Mat& img, float x, float y, float& out) {
    if (x < 0.0f || y < 0.0f || x > static_cast<float>(img.cols - 1) || y > static_cast<float>(img.rows - 1)) {
        return false;
    }
    const int x0 = static_cast<int>(x);
    const int y0 = static_cast<int>(y);
    const int x1 = (x0 + 1 < img.cols) ? x0 + 1 : x0;
    const int y1 = (y0 + 1 < img.rows) ? y0 + 1 : y0;
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const float v00 = static_cast<float>(img.at<uchar>(y0, x0));
    const float v10 = static_cast<float>(img.at<uchar>(y0, x1));
    const float v01 = static_cast<float>(img.at<uchar>(y1, x0));
    const float v11 = static_cast<float>(img.at<uchar>(y1, x1));
    out = (v00 * (1.0f - fx) + v10 * fx) * (1.0f - fy) + (v01 * (1.0f - fx) + v11 * fx) * fy;
    return true;
}

// 沿 [p0,p1] 以 1px 步长采样，positions 为每点的弧长位置
std::vector<float> SampleProfile(const cv::Mat& img, cv::Point2f p0, cv::Point2f p1, std::vector<float>& positions) {
    std::vector<float> profile;
    const float dx = p1.x - p0.x;
    const float dy = p1.y - p0.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    const int n = static_cast<int>(std::floor(len)) + 1;
    if (n < 3) return profile;

    profile.resize(static_cast<size_t>(n));
    positions.resize(static_cast<size_t>(n));
    const float ux = dx / len;
    const float uy = dy / len;
    for (int i = 0; i < n; ++i) {
        const float s = static_cast<float>(i);
        positions[static_cast<size_t>(i)] = s;
        float v = 0.0f;
        // 越界记为 -1，后续平滑/求导会跳过负值
        profile[static_cast<size_t>(i)] = SampleGray(img, p0.x + ux * s, p0.y + uy * s, v) ? v : -1.0f;
    }
    return profile;
}

void SmoothProfile(std::vector<float>& p, int r) {
    if (r <= 0 || p.size() < static_cast<size_t>(2 * r + 1)) return;
    std::vector<float> tmp(p.size());
    for (size_t i = 0; i < p.size(); ++i) {
        float sum = 0.0f;
        int cnt = 0;
        for (int k = -r; k <= r; ++k) {
            const long long idx = static_cast<long long>(i) + k;
            if (idx < 0 || idx >= static_cast<long long>(p.size())) continue;
            const float v = p[static_cast<size_t>(idx)];
            if (v < 0.0f) continue;
            sum += v;
            ++cnt;
        }
        tmp[i] = (cnt > 0) ? sum / static_cast<float>(cnt) : p[i];
    }
    p.swap(tmp);
}

std::vector<float> DerivativeProfile(const std::vector<float>& p) {
    std::vector<float> d(p.size(), 0.0f);
    for (size_t i = 1; i + 1 < p.size(); ++i) {
        if (p[i - 1] < 0.0f || p[i + 1] < 0.0f) continue;
        d[i] = (p[i + 1] - p[i - 1]) * 0.5f;
    }
    return d;
}

// 导数局部极值 + 抛物线插值 → 亚像素边缘
void FindProfileEdges(const std::vector<float>& deriv, const std::vector<float>& positions, float minMagnitude,
                      int polarity, float smoothScale, std::vector<float>& outPositions,
                      std::vector<float>& outMagnitudes, std::vector<int>& outPolarities) {
    for (size_t i = 1; i + 1 < deriv.size(); ++i) {
        const float dv = deriv[i] * smoothScale;
        if (std::fabs(dv) < minMagnitude) continue;

        // 只取 |导数| 的局部极大
        const float dm = deriv[i - 1] * smoothScale;
        const float dp = deriv[i + 1] * smoothScale;
        const bool isMax = (dv > dm && dv >= dp);
        const bool isMin = (dv < dm && dv <= dp);
        if (!isMax && !isMin) continue;

        const int pol = (dv > 0.0f) ? 1 : -1;
        if (polarity != 0 && pol != polarity) continue;

        const float denom = dm - 2.0f * dv + dp;
        float frac = 0.0f;
        if (std::fabs(denom) > 1e-9f) frac = 0.5f * (dm - dp) / denom;
        frac = std::clamp(frac, -0.5f, 0.5f);

        outPositions.push_back(positions[i] + frac);
        outMagnitudes.push_back(std::fabs(dv));
        outPolarities.push_back(pol);
    }
}

// 总最小二乘（PCA）直线拟合：返回 (vx, vy, x0, y0)。
// 不用 cv::fitLine —— OpenCV 5.0 已经把它移出 cv 命名空间，
// 而且 TLS 本来就是这个场景（点到直线垂距最小）的理论最优解。
bool FitLineTLS(const std::vector<cv::Point2f>& pts, cv::Vec4f& line) {
    if (pts.size() < 2) return false;

    double mx = 0.0, my = 0.0;
    for (const auto& p : pts) {
        mx += p.x;
        my += p.y;
    }
    mx /= static_cast<double>(pts.size());
    my /= static_cast<double>(pts.size());

    double sxx = 0.0, syy = 0.0, sxy = 0.0;
    for (const auto& p : pts) {
        const double dx = p.x - mx;
        const double dy = p.y - my;
        sxx += dx * dx;
        syy += dy * dy;
        sxy += dx * dy;
    }

    // 协方差矩阵主方向：theta = 0.5 * atan2(2*sxy, sxx - syy)
    const double theta = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
    line = cv::Vec4f(static_cast<float>(std::cos(theta)), static_cast<float>(std::sin(theta)),
                     static_cast<float>(mx), static_cast<float>(my));
    return true;
}

// 鲁棒直线拟合：RANSAC 定内点 + PCA 精修。返回内点数。
//
// 两个关键点：
//   1. 内点判据是**固定像素距离**（2px），不是 "MAD 3σ" 之类的自适应阈值。
//      杠杆点会让残差分布偏斜，σ 被撑大后反而把该剔除的离群点吞进共识集。
//   2. 固定种子，结果可复现（同一张图两次运行数值完全一样，便于回归比对）。
//
// 为什么必须有这一步：不做离群点剔除时，只要有一条扫描线抓到了别的边
// （噪声、反光、第二条边），TLS 拟合就被那个点拉偏——实测同一 ROI 上
// 角度能从 88° 歪到 69°，肉眼一看就是"抓歪了"。
int FitLineRobust(const std::vector<cv::Point2f>& pts, cv::Vec4f& line, int maxIters = 100, float maxDist = 2.0f) {
    const int n = static_cast<int>(pts.size());
    if (n < 2) return 0;

    std::vector<char> bestMask;
    int bestCount = 1;

    uint32_t seed = 12345u; // 固定种子（数值随意，只要固定）
    auto nextRand = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    };

    for (int it = 0; it < maxIters; ++it) {
        const int i0 = static_cast<int>(nextRand() % static_cast<uint32_t>(n));
        const int i1 = static_cast<int>(nextRand() % static_cast<uint32_t>(n));
        if (i0 == i1) continue;

        float dx = pts[i1].x - pts[i0].x;
        float dy = pts[i1].y - pts[i0].y;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-9f) continue;
        dx /= len;
        dy /= len;

        int count = 0;
        std::vector<char> mask(static_cast<size_t>(n), 0);
        for (int i = 0; i < n; ++i) {
            const float ex = pts[i].x - pts[i0].x;
            const float ey = pts[i].y - pts[i0].y;
            if (std::fabs(ex * dy - ey * dx) <= maxDist) { // 点到假设直线的垂距
                mask[static_cast<size_t>(i)] = 1;
                ++count;
            }
        }

        if (count > bestCount) {
            bestCount = count;
            bestMask = mask;
            if (static_cast<float>(count) > static_cast<float>(n) * 0.9f) break; // 共识已占绝对多数
        }
    }

    if (bestMask.empty()) { // 退化：退化成普通 PCA
        FitLineTLS(pts, line);
        return n;
    }

    std::vector<cv::Point2f> keep;
    keep.reserve(static_cast<size_t>(bestCount));
    for (int i = 0; i < n; ++i) {
        if (bestMask[static_cast<size_t>(i)]) keep.push_back(pts[static_cast<size_t>(i)]);
    }

    if (keep.size() < 2) {
        FitLineTLS(pts, line);
        return n;
    }
    FitLineTLS(keep, line);
    return static_cast<int>(keep.size());
}

// 无限直线 (c, d) 与线段 a→b 的交点
bool IntersectLineWithSegment(float cx, float cy, float dx, float dy, cv::Point2f a, cv::Point2f b,
                              cv::Point2f& out) {
    const float ex = b.x - a.x;
    const float ey = b.y - a.y;
    const float det = dx * ey - dy * ex;
    if (std::fabs(det) < 1e-9f) return false; // 平行
    const float rx = a.x - cx;
    const float ry = a.y - cy;
    const float t = (rx * ey - ry * ex) / det;
    out = cv::Point2f(cx + dx * t, cy + dy * t);
    return true;
}

// 拟合直线延长后与 ROI 两条"扫描边"求交，交点即线段端点。
//
// 好处：线段横贯整个卡尺长度，
// 不会因为首尾几条扫描线漏检而变短（用点云极值就会缩）。
// 水平扫描(左右) → 上边/下边；垂直扫描(上下) → 左边/右边。
bool TryIntersectRoiEdges(float cx, float cy, float dx, float dy, const cv::Point2f pts[4], ScanDirection dir,
                          cv::Point2f& p1, cv::Point2f& p2) {
    // cv::RotatedRect::points() 顺序：p0=BL, p1=TL, p2=TR, p3=BR
    cv::Point2f a1, a2, b1, b2;
    if (dir == ScanDirection::LeftToRight || dir == ScanDirection::RightToLeft) {
        a1 = pts[1]; a2 = pts[2]; // 上边
        b1 = pts[3]; b2 = pts[0]; // 下边
    } else {
        a1 = pts[0]; a2 = pts[1]; // 左边
        b1 = pts[2]; b2 = pts[3]; // 右边
    }
    if (!IntersectLineWithSegment(cx, cy, dx, dy, a1, a2, p1)) return false;
    if (!IntersectLineWithSegment(cx, cy, dx, dy, b1, b2, p2)) return false;
    return true;
}

// 代数（Kasa）圆最小二乘拟合
bool FitCircleKasa(const std::vector<cv::Point2f>& pts, cv::Point2f& center, float& radius) {
    if (pts.size() < 3) return false;

    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, sxz = 0, syz = 0, sz = 0;
    for (const auto& p : pts) {
        const double x = p.x, y = p.y;
        const double z = x * x + y * y;
        sx += x;
        sy += y;
        sxx += x * x;
        syy += y * y;
        sxy += x * y;
        sxz += x * z;
        syz += y * z;
        sz += z;
    }

    const double n = static_cast<double>(pts.size());
    cv::Mat A = cv::Mat::zeros(3, 3, CV_64F);
    A.at<double>(0, 0) = sxx;
    A.at<double>(0, 1) = sxy;
    A.at<double>(0, 2) = sx;
    A.at<double>(1, 0) = sxy;
    A.at<double>(1, 1) = syy;
    A.at<double>(1, 2) = sy;
    A.at<double>(2, 0) = sx;
    A.at<double>(2, 1) = sy;
    A.at<double>(2, 2) = n;

    cv::Mat b = cv::Mat::zeros(3, 1, CV_64F);
    b.at<double>(0, 0) = -sxz;
    b.at<double>(1, 0) = -syz;
    b.at<double>(2, 0) = -sz;

    cv::Mat sol;
    if (!cv::solve(A, b, sol)) return false;

    const double a = sol.at<double>(0, 0);
    const double bb = sol.at<double>(1, 0);
    const double c = sol.at<double>(2, 0);
    const double cx = -0.5 * a;
    const double cy = -0.5 * bb;
    const double r2 = cx * cx + cy * cy - c;
    if (r2 <= 0.0) return false;

    center = cv::Point2f(static_cast<float>(cx), static_cast<float>(cy));
    radius = static_cast<float>(std::sqrt(r2));
    return true;
}

float DistToCircle2(cv::Point2f p, cv::Point2f c, float r) {
    const float d = std::sqrt((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y)) - r;
    return d * d;
}

int PolarityToSign(Polarity p) {
    switch (p) {
    case Polarity::DarkToLight:
        return 1;
    case Polarity::LightToDark:
        return -1;
    default:
        return 0;
    }
}

// 按扫描方向把 RotatedRect 的 4 角映射成 (起始边 A→B, 终止边 A→B)
// pts 顺序：p0-p1 左、p1-p2 上、p2-p3 右、p3-p0 下
struct ScanFrame {
    cv::Point2f startA, startB, endA, endB;
};

ScanFrame FrameFor(const cv::Point2f pts[4], ScanDirection dir) {
    ScanFrame f{};
    switch (dir) {
    case ScanDirection::LeftToRight:
        f.startA = pts[0];
        f.startB = pts[1];
        f.endA = pts[3];
        f.endB = pts[2];
        break;
    case ScanDirection::RightToLeft:
        f.startA = pts[2];
        f.startB = pts[3];
        f.endA = pts[1];
        f.endB = pts[0];
        break;
    case ScanDirection::TopToBottom:
        f.startA = pts[1];
        f.startB = pts[2];
        f.endA = pts[0];
        f.endB = pts[3];
        break;
    case ScanDirection::BottomToTop:
    default:
        f.startA = pts[3];
        f.startB = pts[0];
        f.endA = pts[2];
        f.endB = pts[1];
        break;
    }
    return f;
}

} // namespace

EdgeResult FindEdge(const cv::Mat& gray, const cv::RotatedRect& roi, const EdgeParams& params) {
    EdgeResult out;
    if (gray.empty()) {
        out.message = "图像为空";
        return out;
    }
    if (gray.channels() != 1) {
        out.message = "输入必须是单通道灰度图";
        return out;
    }

    cv::Point2f pts[4];
    roi.points(pts);
    const ScanFrame f = FrameFor(pts, params.direction);

    const float scanLen = std::sqrt((f.endA.x - f.startA.x) * (f.endA.x - f.startA.x) +
                                    (f.endA.y - f.startA.y) * (f.endA.y - f.startA.y));
    if (scanLen < 3.0f) {
        out.message = "ROI 太窄（扫描方向长度 < 3px）";
        return out;
    }

    const float sideLen =
        std::sqrt((f.startB.x - f.startA.x) * (f.startB.x - f.startA.x) + (f.startB.y - f.startA.y) * (f.startB.y - f.startA.y));
    const float interval = params.scanInterval > 0.5f ? params.scanInterval : 1.0f;
    const int nLines = std::max(1, static_cast<int>(std::floor(sideLen / interval)) + 1);

    const int pol = PolarityToSign(params.polarity);
    const float smoothScale = static_cast<float>(2 * params.smoothRadius + 1);
    const int smoothRadius = std::max(0, params.smoothRadius);

    std::vector<std::vector<cv::Point2f>> groups;

    for (int li = 0; li < nLines; ++li) {
        // 沿起始边按 t 插值出扫描线两端（终点边同比例插值，保证扫描线落在 ROI 内）
        const float t = (nLines > 1) ? sideLen * static_cast<float>(li) / static_cast<float>(nLines - 1) : 0.5f * sideLen;
        const cv::Point2f p0(f.startA.x + (f.startB.x - f.startA.x) * t / sideLen,
                             f.startA.y + (f.startB.y - f.startA.y) * t / sideLen);
        const cv::Point2f p1(f.endA.x + (f.endB.x - f.endA.x) * t / sideLen,
                             f.endA.y + (f.endB.y - f.endA.y) * t / sideLen);

        const float lx = p1.x - p0.x, ly = p1.y - p0.y;
        const float llen = std::sqrt(lx * lx + ly * ly);
        if (llen < 1e-6f) continue;
        const float ux = lx / llen;
        const float uy = ly / llen;

        std::vector<float> positions;
        std::vector<float> prof = SampleProfile(gray, p0, p1, positions);
        if (prof.size() < 5) continue;

        SmoothProfile(prof, smoothRadius);
        const std::vector<float> deriv = DerivativeProfile(prof);

        std::vector<float> ePos, eMag;
        std::vector<int> ePol;
        FindProfileEdges(deriv, positions, params.edgeStrength, pol, smoothScale, ePos, eMag, ePol);

        if (!params.allEdges && !ePos.empty()) {
            // 只保留第 edgeIndex 条（1 基；超出取最后一条）——"第几条边"的语义
            const size_t keep = static_cast<size_t>(params.edgeIndex <= 1
                                                        ? 1
                                                        : (params.edgeIndex >= static_cast<int>(ePos.size())
                                                               ? static_cast<int>(ePos.size())
                                                               : params.edgeIndex)) -
                                1;
            ePos[0] = ePos[keep];
            eMag[0] = eMag[keep];
            ePol[0] = ePol[keep];
            ePos.resize(1);
            eMag.resize(1);
            ePol.resize(1);
        }

        for (size_t e = 0; e < ePos.size(); ++e) {
            EdgePoint ep;
            ep.pt = cv::Point2f(p0.x + ux * ePos[e], p0.y + uy * ePos[e]);
            ep.magnitude = eMag[e];
            ep.polarity = ePol[e];
            ep.lineIndex = li;

            if (groups.size() <= e) groups.resize(e + 1);
            groups[e].push_back(ep.pt);
            out.points.push_back(ep);
        }
    }

    out.groups = groups;

    // 每组：RANSAC 定内点 → PCA 精修 → 端点用 ROI 边界求交
    for (size_t g = 0; g < groups.size(); ++g) {
        if (groups[g].size() < 2) {
            out.lines.push_back(cv::Vec4f(1.0f, 0.0f, groups[g].empty() ? 0.0f : groups[g][0].x,
                                          groups[g].empty() ? 0.0f : groups[g][0].y));
            out.segments.emplace_back(cv::Point2f(), cv::Point2f());
            out.inlierCounts.push_back(static_cast<int>(groups[g].size()));
            out.outlierCounts.push_back(0);
            continue;
        }

        cv::Vec4f line;
        const int inliers = FitLineRobust(groups[g], line);
        const cv::Point2f v(line[0], line[1]);
        const cv::Point2f c(line[2], line[3]);

        cv::Point2f segA, segB;
        if (TryIntersectRoiEdges(c.x, c.y, v.x, v.y, pts, params.direction, segA, segB)) {
            out.segments.emplace_back(segA, segB);
        } else {
            // 退化（拟合线与那两条边近平行）：用内点在主方向上的投影包络
            float tmin = std::numeric_limits<float>::max();
            float tmax = std::numeric_limits<float>::lowest();
            for (const auto& p : groups[g]) {
                const float t = (p.x - c.x) * v.x + (p.y - c.y) * v.y;
                tmin = std::min(tmin, t);
                tmax = std::max(tmax, t);
            }
            out.segments.emplace_back(cv::Point2f(c.x + v.x * tmin, c.y + v.y * tmin),
                                      cv::Point2f(c.x + v.x * tmax, c.y + v.y * tmax));
        }

        out.lines.push_back(line);
        out.inlierCounts.push_back(inliers);
        out.outlierCounts.push_back(static_cast<int>(groups[g].size()) - inliers);
    }

    out.ok = !out.points.empty();
    if (!out.ok) out.message = "未找到满足强度的边缘";
    return out;
}

VertexResult FindVertex(const cv::Mat& gray, const cv::RotatedRect& roi, const EdgeParams& params) {
    VertexResult out;
    if (gray.empty() || gray.channels() != 1) {
        out.message = "输入必须是单通道灰度图";
        return out;
    }

    cv::Point2f pts[4];
    roi.points(pts);
    const ScanFrame f = FrameFor(pts, params.direction);

    const float scanLen = std::sqrt((f.endA.x - f.startA.x) * (f.endA.x - f.startA.x) +
                                    (f.endA.y - f.startA.y) * (f.endA.y - f.startA.y));
    if (scanLen < 3.0f) {
        out.message = "ROI 太窄";
        return out;
    }

    const float sideLen =
        std::sqrt((f.startB.x - f.startA.x) * (f.startB.x - f.startA.x) + (f.startB.y - f.startA.y) * (f.startB.y - f.startA.y));
    const float interval = params.scanInterval > 0.5f ? params.scanInterval : 1.0f;
    const int nLines = std::max(1, static_cast<int>(std::floor(sideLen / interval)) + 1);

    const int pol = PolarityToSign(params.polarity);
    const float smoothScale = static_cast<float>(2 * params.smoothRadius + 1);
    const int smoothRadius = std::max(0, params.smoothRadius);

    // 起始边的外法线（朝扫描方向一侧），用于"到起始边的垂距"
    const float ex = f.startB.x - f.startA.x;
    const float ey = f.startB.y - f.startA.y;
    const float elen = std::sqrt(ex * ex + ey * ey);
    float nx = 0.0f, ny = 0.0f;
    if (elen > 1e-6f) {
        const float dABx = f.endA.x - f.startA.x;
        const float dABy = f.endA.y - f.startA.y;
        const float n1x = -ey / elen, n1y = ex / elen;
        const float n2x = ey / elen, n2y = -ex / elen;
        if (dABx * n1x + dABy * n1y >= dABx * n2x + dABy * n2y) {
            nx = n1x;
            ny = n1y;
        } else {
            nx = n2x;
            ny = n2y;
        }
    }

    float bestD = std::numeric_limits<float>::max();

    for (int li = 0; li < nLines; ++li) {
        const float t = (nLines > 1) ? sideLen * static_cast<float>(li) / static_cast<float>(nLines - 1) : 0.5f * sideLen;
        const cv::Point2f p0(f.startA.x + (f.startB.x - f.startA.x) * t / sideLen,
                             f.startA.y + (f.startB.y - f.startA.y) * t / sideLen);
        const cv::Point2f p1(f.endA.x + (f.endB.x - f.endA.x) * t / sideLen,
                             f.endA.y + (f.endB.y - f.endA.y) * t / sideLen);

        const float lx = p1.x - p0.x, ly = p1.y - p0.y;
        const float llen = std::sqrt(lx * lx + ly * ly);
        if (llen < 1e-6f) continue;
        const float ux = lx / llen;
        const float uy = ly / llen;

        std::vector<float> positions;
        std::vector<float> prof = SampleProfile(gray, p0, p1, positions);
        if (prof.size() < 5) continue;

        SmoothProfile(prof, smoothRadius);
        const std::vector<float> deriv = DerivativeProfile(prof);

        std::vector<float> ePos, eMag;
        std::vector<int> ePol;
        FindProfileEdges(deriv, positions, params.edgeStrength, pol, smoothScale, ePos, eMag, ePol);
        if (ePos.empty()) continue;

        EdgePoint ep;
        ep.pt = cv::Point2f(p0.x + ux * ePos[0], p0.y + uy * ePos[0]);
        ep.magnitude = eMag[0];
        ep.polarity = ePol[0];
        ep.lineIndex = li;
        out.points.push_back(ep);

        // 顶点 = 到起始边垂距最小的那个"首个边缘点"
        const float d = (ep.pt.x - f.startA.x) * nx + (ep.pt.y - f.startA.y) * ny;
        if (d < bestD) {
            bestD = d;
            out.pt = cv::Point2f(std::round(ep.pt.x), std::round(ep.pt.y)); // 顶点取整（与原实现一致）
            out.magnitude = ep.magnitude;
            out.polarity = ep.polarity;
            out.scanLine = li;
        }
    }

    out.ok = bestD < std::numeric_limits<float>::max();
    if (!out.ok) out.message = "未找到顶点";
    return out;
}

CircleResult FindCircle(const cv::Mat& gray, const CircleParams& params) {
    CircleResult out;
    if (gray.empty() || gray.channels() != 1) {
        out.message = "输入必须是单通道灰度图";
        return out;
    }
    if (params.outerRadius <= params.innerRadius || params.innerRadius < 0.0f) {
        out.message = "环形 ROI 半径非法（需 0 <= inner < outer）";
        return out;
    }

    const cv::Point2f c = params.center;

    // 角度跨度，支持跨界（如 350° → 10°）：用取模而非钳制
    float span = params.endAngleDeg - params.startAngleDeg;
    while (span <= 0.0f) span += 360.0f;
    while (span > 360.0f) span -= 360.0f;

    const int nRadial = std::max(5, static_cast<int>(std::round(params.outerRadius - params.innerRadius)) + 1);
    (void)nRadial; // 采样点数由 SampleProfile 内部按长度决定

    const float stepDeg = std::clamp(params.angleStepDeg, 0.05f, 30.0f);
    const float spanRad = span * static_cast<float>(CV_PI) / 180.0f;
    const int nAngular = std::max(8, static_cast<int>(std::floor(spanRad / (stepDeg * static_cast<float>(CV_PI) / 180.0f))) + 1);

    const float startRad = params.startAngleDeg * static_cast<float>(CV_PI) / 180.0f;
    const int pol = PolarityToSign(params.polarity);
    const float smoothScale = static_cast<float>(2 * params.smoothRadius + 1);
    const int smoothRadius = std::max(0, params.smoothRadius);

    std::vector<cv::Point2f> pts;

    for (int ai = 0; ai < nAngular; ++ai) {
        const float ang = (nAngular > 1) ? startRad + spanRad * static_cast<float>(ai) / static_cast<float>(nAngular - 1)
                                         : startRad;
        const float cosA = std::cos(ang);
        const float sinA = std::sin(ang);
        const cv::Point2f pIn(c.x + params.innerRadius * cosA, c.y + params.innerRadius * sinA);
        const cv::Point2f pOut(c.x + params.outerRadius * cosA, c.y + params.outerRadius * sinA);

        // 径向扫描方向决定 profile 起点（从内向外 / 从外向内）
        const cv::Point2f pS = params.outsideIn ? pOut : pIn;
        const cv::Point2f pE = params.outsideIn ? pIn : pOut;

        std::vector<float> positions;
        std::vector<float> prof = SampleProfile(gray, pS, pE, positions);
        if (prof.size() < 5) continue;

        SmoothProfile(prof, smoothRadius);
        const std::vector<float> deriv = DerivativeProfile(prof);

        std::vector<float> ePos, eMag;
        std::vector<int> ePol;
        FindProfileEdges(deriv, positions, params.edgeStrength, pol, smoothScale, ePos, eMag, ePol);
        if (ePos.empty()) continue;

        // 每条射线只取沿扫描方向的第一个边缘（内→外取最内圈，外→内取最外圈）
        const float dx = pE.x - pS.x;
        const float dy = pE.y - pS.y;
        const float segLen = std::sqrt(dx * dx + dy * dy);
        if (segLen < 1e-6f) continue;

        EdgePoint ep;
        ep.pt = cv::Point2f(pS.x + dx * ePos[0] / segLen, pS.y + dy * ePos[0] / segLen);
        ep.magnitude = eMag[0];
        ep.polarity = ePol[0];
        ep.lineIndex = ai;
        out.points.push_back(ep);
        pts.push_back(ep.pt);
    }

    if (pts.size() < 3) {
        out.message = "有效边缘点不足 3 个";
        return out;
    }

    std::vector<cv::Point2f> fitPts = pts;

    // RANSAC 剔除离群点（固定种子，结果可复现）
    if (params.useRansac && pts.size() >= 6) {
        std::mt19937 rng(12345);
        const size_t maxIter = 60;
        std::vector<cv::Point2f> bestInliers;
        std::uniform_int_distribution<size_t> uni(0, pts.size() - 1);

        for (size_t it = 0; it < maxIter; ++it) {
            const std::vector<cv::Point2f> sample{ pts[uni(rng)], pts[uni(rng)], pts[uni(rng)] };
            cv::Point2f cc;
            float rr = 0.0f;
            if (!FitCircleKasa(sample, cc, rr)) continue;

            std::vector<cv::Point2f> inliers;
            const float thr2 = params.ransacThreshold * params.ransacThreshold;
            for (const auto& p : pts) {
                if (DistToCircle2(p, cc, rr) < thr2) inliers.push_back(p);
            }
            if (inliers.size() > bestInliers.size()) bestInliers = inliers;
        }
        if (bestInliers.size() >= 3) fitPts = bestInliers;
    }

    cv::Point2f fitted;
    float radius = 0.0f;
    if (!FitCircleKasa(fitPts, fitted, radius)) {
        out.message = "圆拟合失败（点可能共线）";
        return out;
    }

    out.center = fitted;
    out.radius = radius;
    out.ok = true;
    return out;
}

} // namespace wp::vision
