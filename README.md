**中文** | [English](README.en.md)

# wplite_opencv

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows-0078D6.svg)](#)
[![C++](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](#)
[![OpenCV](https://img.shields.io/badge/OpenCV-5.x-green.svg)](#)

**WpfLite 的图像 / 视觉扩展库**：在 [wplite](https://github.com/534114658/wplite) 核心 UI 框架之上提供
`cv::Mat` ↔ BGRA 桥接、Unicode 路径安全的图像 IO、基础算子（灰度化 / Canny / 测速）、
以及工业视觉测量算法（卡尺抓边 / 抓圆 / 抓顶点）、点云文件读取（PLY / PCD → `PointCloudView`）。

> ⚠️ **AI 生成声明**：本仓库代码由 AI 生成（AI-generated），未经人工逐行审查。
> 按 MIT 许可「按现状」（AS IS）提供，不对正确性、完整性或特定适用性作任何明示或暗示的担保，
> 使用者应自行评估并承担使用风险。详见 [免责声明](#免责声明)。

## 截图

![vision_demo](docs/screenshots/vision-demo.png)

![image_demo](docs/screenshots/image-demo.png)

![pointcloud_demo](docs/screenshots/pointcloud-demo.png)

---

## 依赖

| 依赖 | 说明 |
|---|---|
| **wplite** | 核心 UI 框架。默认从并列目录 `../wplite` 引入，可用 `-DWPLITE_DIR=<路径>` 覆盖 |
| **OpenCV 5.x** | 通过 `find_package(OpenCV)` 查找，可用 `-DWP_OPENCV_DIR=<含 OpenCVConfig.cmake 的目录>` 指定 |

目录布局（两个仓库克隆到并列目录即可直接配置）：

```
<任意目录>/
├── wplite/
└── wplite_opencv/
```

---

## 快速开始

前提：**Visual Studio 2022** + **CMake ≥ 3.20** + **OpenCV**（Windows x64，含 `OpenCVConfig.cmake`）。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
      -DWP_OPENCV_DIR=C:\path\to\opencv\build
cmake --build build --config Release
```

若 OpenCV 已在 `CMAKE_PREFIX_PATH` / 系统路径中，可省略 `-DWP_OPENCV_DIR`。

运行前需要 OpenCV 运行时 DLL（`opencv_world*.dll`）在 `PATH` 中，或拷到 exe 旁边：

```powershell
$env:PATH = "C:\path\to\opencv\build\x64\vc16\bin;$env:PATH"
.\build\bin\Release\vision_demo.exe
.\build\bin\Release\image_demo.exe
```

---

## 模块

### `src/opencv/`（库 `wplite_opencv`）

| 文件 | 内容 |
|---|---|
| `mat_image.*` | `cv::Mat` → BGRA8 像素缓冲（`BitmapData`）；支持 8U/16U/32F × 1/3/4 通道；灰度 → BGRA |
| `image_io.*` | Unicode 路径安全的图片读写（UTF-8 → UTF-16 → `_wfopen` + `imdecode`） |
| `basic_ops.*` | 灰度化 / Canny / 基准拷贝，带耗时测量（`TimedMat`） |
| `vision_measure.*` | 卡尺抓边 / 抓顶点 / 抓圆（亚像素边缘、RANSAC 稳健拟合） |
| `pointcloud_io.*` | 点云文件读取：PLY（ascii / binary_little_endian；x y z + 可选 red/green/blue）；PCD（ascii / binary；x y z + 可选 rgb）；`binary_compressed` 明确报错 |

### `apps/`（3 个示例程序）

| 程序 | 演示内容 |
|---|---|
| `image_demo.exe` | 图像显示：BGRA 上屏、滚轮缩放、拖拽平移；命令行可传图片路径 |
| `vision_demo.exe` | 六页视觉算法 + 8 种 ROI 工具 + 右键菜单 + 状态条；`--selftest` 跑合成图算法自测 |
| `pointcloud_demo.exe` | 点云读取（PLY / PCD）→ `PointCloudView` 显示（逐点颜色 / 轨道旋转缩放）；命令行可传点云文件路径 |

三个 demo 均支持 `--layout=<路径>`（热重载）与 `--theme=<名字>`。

---

## 许可与第三方

- 本仓库代码采用 **MIT 许可**，见 [LICENSE](LICENSE)。
- 第三方依赖（OpenCV，Apache-2.0）与说明见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)。

## 免责声明

本项目代码由 AI 生成（AI-generated），未经人工逐行审查。
本项目按 MIT 许可「按现状」（AS IS）提供，不对正确性、完整性或特定适用性作任何明示或暗示的担保。
使用本项目所产生的一切后果由使用者自行承担。
