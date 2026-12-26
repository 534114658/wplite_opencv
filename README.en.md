[中文](README.md) | **English**

# wplite_opencv

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows-0078D6.svg)](#)
[![C++](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](#)
[![OpenCV](https://img.shields.io/badge/OpenCV-5.x-green.svg)](#)

**Image / vision extension for WpfLite**: built on top of the [wplite](https://github.com/534114658/wplite) core UI
framework, it provides a `cv::Mat` ↔ BGRA bridge, Unicode-path-safe image IO, basic operators
(grayscale / Canny / timing), and industrial vision measurement algorithms
(caliper edge / circle / vertex finding).

> ⚠️ **AI-generated notice**: the code in this repository is AI-generated and has not been reviewed
> line by line by humans. It is provided "AS IS" under the MIT License, without warranty of any kind,
> express or implied, including but not limited to correctness, completeness, or fitness for a
> particular purpose. Use at your own risk. See [Disclaimer](#disclaimer).

## Screenshots

![vision_demo](docs/screenshots/vision-demo.png)

![image_demo](docs/screenshots/image-demo.png)

---

## Dependencies

| Dependency | Notes |
|---|---|
| **wplite** | Core UI framework. Located at `../wplite` by default; override with `-DWPLITE_DIR=<path>` |
| **OpenCV 5.x** | Found via `find_package(OpenCV)`; optionally pass `-DWP_OPENCV_DIR=<dir with OpenCVConfig.cmake>` |

Layout (clone both repos side by side to configure without extra flags):

```
<some dir>/
├── wplite/
└── wplite_opencv/
```

---

## Quick start

Requirements: **Visual Studio 2022** + **CMake ≥ 3.20** + **OpenCV** (Windows x64, with
`OpenCVConfig.cmake`).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
      -DWP_OPENCV_DIR=C:\path\to\opencv\build
cmake --build build --config Release
```

If OpenCV is already on `CMAKE_PREFIX_PATH` / the system path, omit `-DWP_OPENCV_DIR`.

At runtime the OpenCV DLLs (`opencv_world*.dll`) must be on `PATH` (or copied next to the exe):

```powershell
$env:PATH = "C:\path\to\opencv\build\x64\vc16\bin;$env:PATH"
.\build\bin\Release\vision_demo.exe
.\build\bin\Release\image_demo.exe
```

---

## Modules

### `src/opencv/` (library `wplite_opencv`)

| File | Contents |
|---|---|
| `mat_image.*` | `cv::Mat` → BGRA8 pixel buffer (`BitmapData`); 8U/16U/32F × 1/3/4 channels; gray → BGRA |
| `image_io.*` | Unicode-path-safe image read/write (UTF-8 → UTF-16 → `_wfopen` + `imdecode`) |
| `basic_ops.*` | Grayscale / Canny / baseline copy with timing (`TimedMat`) |
| `vision_measure.*` | Caliper edge / vertex / circle finding (sub-pixel edges, RANSAC robust fitting) |

> Point cloud file readers (PLY/PCD) moved to `wplite_3d` (`src/pointcloud/pointcloud_io.*`;
> the copy in this repo was removed on 2026-12-27).

### `apps/` (2 demos)

| Program | What it shows |
|---|---|
| `image_demo.exe` | Image display: BGRA upload, wheel zoom, drag pan; optional image path on the command line |
| `vision_demo.exe` | Six algorithm pages + 8 ROI tools + context menu + status bar; `--selftest` runs synthetic-image self tests |

Both demos accept `--layout=<path>` (hot reload) and `--theme=<name>`.

---

## License & third-party

- Released under the **MIT License** — see [LICENSE](LICENSE).
- Third-party dependencies (OpenCV, Apache-2.0): see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## Disclaimer

The code in this repository is AI-generated and has not been reviewed line by line by humans.
It is provided "AS IS" under the MIT License, without warranty of any kind, express or implied.
You assume all risk for any consequences of using this project.
