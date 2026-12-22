// 点云文件读取：PLY / PCD（ASCII + 二进制小端）。
//
// 分层约定：PointCloudView 只吃 Point3 / Color（wplite 侧，零第三方依赖）；
// 文件格式解析属于数据 IO，和 image_io 同类，放 wplite_opencv。
// 解析本身只用标准库，不碰 cv::（本库链接 OpenCV 是另一回事）。
//
// 支持范围（够显示用，不是完整规范）：
//   PLY  ascii / binary_little_endian；vertex 的 x/y/z + 可选 red/green/blue（uchar 或 float）
//   PCD  ascii / binary；FIELDS 里按名找 x/y/z + 可选 rgb（4 字节打包色）；
//        binary_compressed 明确报错（LZF 解压不在本模块范围）
#pragma once

#include "core/base.h"
#include "ui/controls/point_cloud_view.h"

#include <string>
#include <vector>

namespace wp {

struct PointCloudData {
    std::vector<Point3> points;
    std::vector<Color> colors; // 与 points 等长；文件没带颜色时为空

    bool HasColors() const { return !colors.empty() && colors.size() == points.size(); }
    bool ok = false;
    std::string error; // ok=false 时的中文原因（含"哪一步不行"，不要只说"打不开"）
};

// utf8Path 为 UTF-8 路径（中文/空格路径走 _wfopen，不受代码页影响）
PointCloudData LoadPointCloud(const std::string& utf8Path); // 按扩展名分派 .ply / .pcd
PointCloudData LoadPly(const std::string& utf8Path);
PointCloudData LoadPcd(const std::string& utf8Path);

} // namespace wp
