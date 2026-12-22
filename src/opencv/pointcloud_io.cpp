#include "opencv/pointcloud_io.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace wp {

namespace {

bool ReadAll(const std::string& utf8Path, std::vector<u8>& out, std::string& err) {
    const std::wstring w = ToWide(utf8Path);
    FILE* f = _wfopen(w.c_str(), L"rb");
    if (!f) {
        err = "打不开文件（路径或权限）";
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) {
        std::fclose(f);
        err = "读文件失败";
        return false;
    }
    out.resize(static_cast<size_t>(n));
    const size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    out.resize(got);
    return true;
}

// 读一行（不含行尾 \r\n）；pos 推进到下一行开头
bool NextLine(const std::vector<u8>& d, size_t& pos, std::string& line) {
    if (pos >= d.size()) return false;
    size_t e = pos;
    while (e < d.size() && d[e] != '\n') ++e;
    size_t e2 = e;
    if (e2 > pos && d[e2 - 1] == '\r') --e2;
    line.assign(reinterpret_cast<const char*>(d.data() + pos), e2 - pos);
    pos = (e < d.size()) ? e + 1 : e;
    return true;
}

void Trim(std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    s = s.substr(b, e - b);
}

std::vector<std::string> SplitWs(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        const size_t b = i;
        while (i < s.size() && !(s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        if (i > b) out.push_back(s.substr(b, i - b));
    }
    return out;
}

// 流式读下一个空白分隔 token（二进制数据区后面的 ASCII 点云用）
bool NextToken(const std::vector<u8>& d, size_t& pos, std::string& tok) {
    while (pos < d.size() && (d[pos] == ' ' || d[pos] == '\t' || d[pos] == '\r' || d[pos] == '\n')) ++pos;
    if (pos >= d.size()) return false;
    const size_t b = pos;
    while (pos < d.size() && !(d[pos] == ' ' || d[pos] == '\t' || d[pos] == '\r' || d[pos] == '\n')) ++pos;
    tok.assign(reinterpret_cast<const char*>(d.data() + b), pos - b);
    return true;
}

std::string Lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool EndsWithI(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && Lower(s.substr(s.size() - n)) == suffix;
}

// ---------------- PLY ----------------

struct PlyProp {
    std::string name;
    std::string type; // 标量属性：类型名（float / uchar / ...）
    bool isList = false;
    std::string countType;
    std::string itemType;
};

struct PlyElem {
    std::string name;
    size_t count = 0;
    std::vector<PlyProp> props;
};

size_t PlyTypeSize(const std::string& t) {
    if (t == "char" || t == "uchar" || t == "int8" || t == "uint8") return 1;
    if (t == "short" || t == "ushort" || t == "int16" || t == "uint16") return 2;
    if (t == "int" || t == "uint" || t == "int32" || t == "uint32" || t == "float" || t == "float32") return 4;
    if (t == "double" || t == "float64") return 8;
    return 0;
}

bool PlyIsFloatType(const std::string& t) {
    return t == "float" || t == "float32" || t == "double" || t == "float64";
}

// 小端按类型读一个数值（返回 double；颜色判定时按类型也可以直接再读整数）
double PlyReadNum(const u8* p, const std::string& t) {
    if (t == "char" || t == "int8") {
        std::int8_t v;
        std::memcpy(&v, p, 1);
        return v;
    }
    if (t == "uchar" || t == "uint8") return p[0];
    if (t == "short" || t == "int16") {
        std::int16_t v;
        std::memcpy(&v, p, 2);
        return v;
    }
    if (t == "ushort" || t == "uint16") {
        std::uint16_t v;
        std::memcpy(&v, p, 2);
        return v;
    }
    if (t == "int" || t == "int32") {
        std::int32_t v;
        std::memcpy(&v, p, 4);
        return v;
    }
    if (t == "uint" || t == "uint32") {
        std::uint32_t v;
        std::memcpy(&v, p, 4);
        return v;
    }
    if (t == "float" || t == "float32") {
        float v;
        std::memcpy(&v, p, 4);
        return v;
    }
    if (t == "double" || t == "float64") {
        double v;
        std::memcpy(&v, p, 8);
        return v;
    }
    return 0.0;
}

void PlyAppendColor(PointCloudData& out, bool hasCol, bool colorIsFloat, double r, double g, double b) {
    if (!hasCol) return;
    if (!colorIsFloat) {
        r /= 255.0;
        g /= 255.0;
        b /= 255.0;
    }
    out.colors.push_back(Color{ static_cast<f32>(std::clamp(r, 0.0, 1.0)), static_cast<f32>(std::clamp(g, 0.0, 1.0)),
                                static_cast<f32>(std::clamp(b, 0.0, 1.0)) });
}

} // namespace

PointCloudData LoadPly(const std::string& utf8Path) {
    PointCloudData out;
    std::vector<u8> d;
    if (!ReadAll(utf8Path, d, out.error)) return out;

    size_t pos = 0;
    std::string line;
    if (!NextLine(d, pos, line)) {
        out.error = "文件为空";
        return out;
    }
    Trim(line);
    if (line != "ply") {
        out.error = "不是 PLY 文件（头行不是 ply）";
        return out;
    }

    std::string fmt;
    std::vector<PlyElem> elems;
    bool sawEnd = false;
    while (NextLine(d, pos, line)) {
        Trim(line);
        if (line.empty()) continue;
        const std::vector<std::string> tok = SplitWs(line);
        if (tok.empty()) continue;
        const std::string k = Lower(tok[0]);
        if (k == "format" && tok.size() >= 2) {
            fmt = tok[1];
        } else if (k == "element" && tok.size() >= 3) {
            PlyElem e;
            e.name = tok[1];
            e.count = static_cast<size_t>(std::strtoull(tok[2].c_str(), nullptr, 10));
            elems.push_back(std::move(e));
        } else if (k == "property" && !elems.empty()) {
            PlyProp p;
            if (tok.size() >= 5 && Lower(tok[1]) == "list") {
                p.isList = true;
                p.countType = tok[2];
                p.itemType = tok[3];
                p.name = tok[4];
            } else if (tok.size() >= 3) {
                p.type = tok[1];
                p.name = tok[2];
            } else {
                continue;
            }
            elems.back().props.push_back(std::move(p));
        } else if (k == "end_header") {
            sawEnd = true;
            break;
        }
    }
    if (!sawEnd) {
        out.error = "PLY 头不完整（没有 end_header）";
        return out;
    }
    if (fmt.empty()) {
        out.error = "PLY 头缺少 format 行";
        return out;
    }

    int vi = -1;
    for (size_t i = 0; i < elems.size(); ++i)
        if (elems[i].name == "vertex") vi = static_cast<int>(i);
    if (vi < 0) {
        out.error = "PLY 里没有 vertex 元素";
        return out;
    }
    const PlyElem& ve = elems[vi];

    // 属性索引：x/y/z + 可选颜色（red/green/blue 或 r/g/b；diffuse_red 系是 Blender 导出的写法）
    int ix = -1, iy = -1, iz = -1, ir = -1, ig = -1, ib = -1;
    bool colorIsFloat = false;
    for (int i = 0; i < static_cast<int>(ve.props.size()); ++i) {
        const PlyProp& p = ve.props[i];
        if (p.isList) continue;
        const std::string n = Lower(p.name);
        if (n == "x") ix = i;
        else if (n == "y") iy = i;
        else if (n == "z") iz = i;
        else if (n == "red" || n == "r" || n == "diffuse_red") {
            ir = i;
            colorIsFloat = PlyIsFloatType(p.type);
        } else if (n == "green" || n == "g" || n == "diffuse_green") ig = i;
        else if (n == "blue" || n == "b" || n == "diffuse_blue") ib = i;
    }
    if (ix < 0 || iy < 0 || iz < 0) {
        out.error = "PLY vertex 缺少 x/y/z 属性";
        return out;
    }
    const bool hasCol = ir >= 0 && ig >= 0 && ib >= 0;

    if (fmt == "ascii") {
        // 跳过 vertex 之前的元素（每元素每行一条记录）
        for (int ei = 0; ei < vi; ++ei)
            for (size_t k = 0; k < elems[ei].count; ++k)
                if (!NextLine(d, pos, line)) break;

        out.points.reserve(ve.count);
        if (hasCol) out.colors.reserve(ve.count);
        const int needIdx = std::max({ ix, iy, iz });
        const int colorIdx = hasCol ? std::max({ ir, ig, ib }) : 0;
        for (size_t k = 0; k < ve.count; ++k) {
            if (!NextLine(d, pos, line)) break; // 文件提前结束：保留已读部分
            const std::vector<std::string> tok = SplitWs(line);
            if (static_cast<int>(tok.size()) <= needIdx) continue; // 坏行跳过
            const double x = std::strtod(tok[ix].c_str(), nullptr);
            const double y = std::strtod(tok[iy].c_str(), nullptr);
            const double z = std::strtod(tok[iz].c_str(), nullptr);
            out.points.push_back(Point3{ static_cast<f32>(x), static_cast<f32>(y), static_cast<f32>(z) });
            if (hasCol) {
                if (static_cast<int>(tok.size()) > colorIdx) {
                    PlyAppendColor(out, true, colorIsFloat, std::strtod(tok[ir].c_str(), nullptr),
                                   std::strtod(tok[ig].c_str(), nullptr), std::strtod(tok[ib].c_str(), nullptr));
                } else {
                    out.colors.push_back(Color{ 1.0f, 1.0f, 1.0f });
                }
            }
        }
    } else if (fmt == "binary_little_endian") {
        for (int ei = 0; ei <= vi; ++ei) {
            const PlyElem& el = elems[ei];
            bool hasList = false;
            for (const PlyProp& p : el.props)
                if (p.isList) hasList = true;

            if (ei == vi) {
                if (hasList) {
                    out.error = "PLY vertex 含 list 属性，暂不支持";
                    return out;
                }
                size_t rec = 0;
                std::vector<size_t> offs(el.props.size());
                for (size_t pi = 0; pi < el.props.size(); ++pi) {
                    offs[pi] = rec;
                    const size_t ts = PlyTypeSize(el.props[pi].type);
                    if (ts == 0) {
                        out.error = "PLY 属性类型不认识: " + el.props[pi].type;
                        return out;
                    }
                    rec += ts;
                }
                if (rec == 0 || pos + rec * el.count > d.size()) {
                    out.error = "PLY 二进制数据被截断";
                    return out;
                }
                out.points.reserve(el.count);
                if (hasCol) out.colors.reserve(el.count);
                for (size_t k = 0; k < el.count; ++k) {
                    const u8* base = d.data() + pos + k * rec;
                    const double x = PlyReadNum(base + offs[ix], el.props[ix].type);
                    const double y = PlyReadNum(base + offs[iy], el.props[iy].type);
                    const double z = PlyReadNum(base + offs[iz], el.props[iz].type);
                    out.points.push_back(Point3{ static_cast<f32>(x), static_cast<f32>(y), static_cast<f32>(z) });
                    if (hasCol)
                        PlyAppendColor(out, true, colorIsFloat, PlyReadNum(base + offs[ir], el.props[ir].type),
                                       PlyReadNum(base + offs[ig], el.props[ig].type),
                                       PlyReadNum(base + offs[ib], el.props[ib].type));
                }
                pos += rec * el.count;
            } else if (hasList) {
                // 有 list 的元素：逐条记录按 list 计数走位（否则无法知道记录多长）
                for (size_t k = 0; k < el.count; ++k) {
                    for (const PlyProp& p : el.props) {
                        if (p.isList) {
                            const size_t cs = PlyTypeSize(p.countType);
                            const size_t isz = PlyTypeSize(p.itemType);
                            if (cs == 0 || isz == 0 || pos + cs > d.size()) {
                                out.error = "PLY 二进制数据被截断";
                                return out;
                            }
                            double cnt = PlyReadNum(d.data() + pos, p.countType);
                            pos += cs;
                            if (cnt < 0.0) cnt = 0.0;
                            const size_t bytes = static_cast<size_t>(cnt) * isz;
                            if (pos + bytes > d.size()) {
                                out.error = "PLY 二进制数据被截断";
                                return out;
                            }
                            pos += bytes;
                        } else {
                            const size_t ts = PlyTypeSize(p.type);
                            if (ts == 0 || pos + ts > d.size()) {
                                out.error = "PLY 二进制数据被截断";
                                return out;
                            }
                            pos += ts;
                        }
                    }
                }
            } else {
                size_t rec = 0;
                for (const PlyProp& p : el.props) rec += PlyTypeSize(p.type);
                if (pos + rec * el.count > d.size()) {
                    out.error = "PLY 二进制数据被截断";
                    return out;
                }
                pos += rec * el.count;
            }
        }
    } else {
        out.error = "不支持的 PLY 格式: " + fmt + "（支持 ascii / binary_little_endian）";
        return out;
    }

    if (out.points.empty()) {
        out.error = "PLY 未读到任何顶点";
        return out;
    }
    out.ok = true;
    return out;
}

// ---------------- PCD ----------------

PointCloudData LoadPcd(const std::string& utf8Path) {
    PointCloudData out;
    std::vector<u8> d;
    if (!ReadAll(utf8Path, d, out.error)) return out;

    size_t pos = 0;
    std::string line;

    std::vector<std::string> fieldNames;
    std::vector<int> sizes;
    std::vector<char> types; // 'F' float / 'I' int / 'U' uint
    std::vector<int> counts;
    size_t points = 0;
    size_t width = 0, height = 0;
    std::string dataKind;

    bool sawData = false;
    while (NextLine(d, pos, line)) {
        Trim(line);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> tok = SplitWs(line);
        if (tok.empty()) continue;
        const std::string k = Lower(tok[0]);
        if (k == "fields") {
            for (size_t i = 1; i < tok.size(); ++i) fieldNames.push_back(tok[i]);
        } else if (k == "size") {
            for (size_t i = 1; i < tok.size(); ++i) sizes.push_back(std::atoi(tok[i].c_str()));
        } else if (k == "type") {
            for (size_t i = 1; i < tok.size(); ++i) types.push_back(tok[i].empty() ? 'F' : tok[i][0]);
        } else if (k == "count") {
            for (size_t i = 1; i < tok.size(); ++i) counts.push_back(std::atoi(tok[i].c_str()));
        } else if (k == "points" && tok.size() >= 2) {
            points = static_cast<size_t>(std::strtoull(tok[1].c_str(), nullptr, 10));
        } else if (k == "width" && tok.size() >= 2) {
            width = static_cast<size_t>(std::strtoull(tok[1].c_str(), nullptr, 10));
        } else if (k == "height" && tok.size() >= 2) {
            height = static_cast<size_t>(std::strtoull(tok[1].c_str(), nullptr, 10));
        } else if (k == "data" && tok.size() >= 2) {
            dataKind = Lower(tok[1]);
            sawData = true;
            break;
        }
    }
    if (!sawData) {
        out.error = "PCD 头不完整（没有 DATA 行）";
        return out;
    }
    if (fieldNames.empty()) {
        out.error = "PCD 头缺少 FIELDS 行";
        return out;
    }
    if (points == 0) points = width * height;

    // FIELDS 数量为准补齐 SIZE/TYPE/COUNT（规范：后面的字段沿用最后一个值）
    const size_t nf = fieldNames.size();
    auto pad = [&](auto& arr, auto def) {
        if (arr.empty()) arr.push_back(def);
        while (arr.size() < nf) arr.push_back(arr.back());
        if (arr.size() > nf) arr.resize(nf);
    };
    pad(sizes, 4);
    pad(types, 'F');
    pad(counts, 1);

    int ix = -1, iy = -1, iz = -1, irgb = -1;
    for (size_t i = 0; i < nf; ++i) {
        const std::string n = Lower(fieldNames[i]);
        if (n == "x") ix = static_cast<int>(i);
        else if (n == "y") iy = static_cast<int>(i);
        else if (n == "z") iz = static_cast<int>(i);
        else if (n == "rgb") irgb = static_cast<int>(i);
    }
    if (ix < 0 || iy < 0 || iz < 0) {
        out.error = "PCD 的 FIELDS 缺少 x/y/z";
        return out;
    }
    const bool hasCol = irgb >= 0;

    auto pushColorFromBits = [&out](u32 bits) {
        out.colors.push_back(Color{ static_cast<f32>((bits >> 16) & 0xFF) / 255.0f,
                                    static_cast<f32>((bits >> 8) & 0xFF) / 255.0f,
                                    static_cast<f32>(bits & 0xFF) / 255.0f });
    };

    if (dataKind == "ascii") {
        out.points.reserve(points);
        if (hasCol) out.colors.reserve(points);
        std::string tok;
        for (size_t k = 0; k < points; ++k) {
            double vals[3] = { 0.0, 0.0, 0.0 };
            bool gotXyz = true;
            u32 rgbBits = 0;
            bool gotRgb = false;

            for (size_t fi = 0; fi < nf; ++fi) {
                for (int c = 0; c < std::max(1, counts[fi]); ++c) {
                    if (!NextToken(d, pos, tok)) {
                        gotXyz = false;
                        break;
                    }
                    if (static_cast<int>(fi) == ix) vals[0] = std::strtod(tok.c_str(), nullptr);
                    else if (static_cast<int>(fi) == iy) vals[1] = std::strtod(tok.c_str(), nullptr);
                    else if (static_cast<int>(fi) == iz) vals[2] = std::strtod(tok.c_str(), nullptr);
                    else if (static_cast<int>(fi) == irgb && c == 0) {
                        // rgb 字段在 ascii 里按 TYPE 写：F=浮点打包位、U/I=整数
                        if (types[fi] == 'F') {
                            const float fv = std::strtof(tok.c_str(), nullptr);
                            std::memcpy(&rgbBits, &fv, 4);
                        } else {
                            rgbBits = static_cast<u32>(std::strtoul(tok.c_str(), nullptr, 10));
                        }
                        gotRgb = true;
                    }
                }
                if (!gotXyz) break;
            }
            if (!gotXyz) break; // 文件提前结束：保留已读部分
            out.points.push_back(Point3{ static_cast<f32>(vals[0]), static_cast<f32>(vals[1]),
                                          static_cast<f32>(vals[2]) });
            if (hasCol) {
                if (gotRgb) pushColorFromBits(rgbBits);
                else out.colors.push_back(Color{ 1.0f, 1.0f, 1.0f });
            }
        }
    } else if (dataKind == "binary") {
        size_t rec = 0;
        std::vector<size_t> offs(nf);
        for (size_t fi = 0; fi < nf; ++fi) {
            offs[fi] = rec;
            rec += static_cast<size_t>(std::max(1, counts[fi])) * static_cast<size_t>(std::max(1, sizes[fi]));
        }
        if (points > 0 && rec > 0 && pos + rec * points > d.size()) {
            out.error = "PCD 二进制数据被截断";
            return out;
        }
        out.points.reserve(points);
        if (hasCol) out.colors.reserve(points);
        for (size_t k = 0; k < points; ++k) {
            const u8* base = d.data() + pos + k * rec;
            auto readF = [&](int fi) -> double {
                const u8* p = base + offs[fi];
                const int sz = sizes[fi];
                if (types[fi] == 'F') {
                    if (sz == 4) {
                        float v;
                        std::memcpy(&v, p, 4);
                        return v;
                    }
                    if (sz == 8) {
                        double v;
                        std::memcpy(&v, p, 8);
                        return v;
                    }
                    return 0.0;
                }
                // I / U：整数坐标字段（少见，但点云里确实有存毫米整数的）
                if (sz == 4) {
                    std::int32_t v;
                    std::memcpy(&v, p, 4);
                    return static_cast<double>(v);
                }
                if (sz == 2) {
                    std::int16_t v;
                    std::memcpy(&v, p, 2);
                    return static_cast<double>(v);
                }
                return 0.0;
            };
            out.points.push_back(Point3{ static_cast<f32>(readF(ix)), static_cast<f32>(readF(iy)),
                                          static_cast<f32>(readF(iz)) });
            if (hasCol) {
                u32 bits = 0;
                const u8* p = base + offs[irgb];
                std::memcpy(&bits, p, 4);
                pushColorFromBits(bits);
            }
        }
        pos += rec * points;
    } else if (dataKind == "binary_compressed") {
        out.error = "PCD 是 binary_compressed（LZF），暂不支持；请另存为 ascii 或 binary";
        return out;
    } else {
        out.error = "PCD 的 DATA 类型不认识: " + dataKind;
        return out;
    }

    if (out.points.empty()) {
        out.error = "PCD 未读到任何点";
        return out;
    }
    out.ok = true;
    return out;
}

PointCloudData LoadPointCloud(const std::string& utf8Path) {
    PointCloudData out;
    if (EndsWithI(utf8Path, ".ply") || EndsWithI(utf8Path, ".pcd")) {
        return EndsWithI(utf8Path, ".ply") ? LoadPly(utf8Path) : LoadPcd(utf8Path);
    }
    out.error = "扩展名不认识（支持 .ply / .pcd）";
    return out;
}

} // namespace wp
