# 第三方声明 / THIRD-PARTY NOTICES

本仓库（wplite_opencv）的源码为原创实现，未复制任何第三方项目的源代码。
它依赖的第三方组件如下：

## ① 编译期第三方依赖

| 组件 | 许可 | 用途 |
|---|---|---|
| **OpenCV 5.x** | Apache License 2.0 | 图像容器 `cv::Mat`、图像编解码（imgcodecs）、图像处理（imgproc） |
| **OpenCASCADE (OCCT) 8.0.2** | LGPL-2.1（带例外条款） | STEP 读写（TKDESTEP/XSBase）、B-Rep 建模（box/cylinder/fillet/fuse/cut）、三角化（BRepMesh）——`src/step/`，`-DWP_WITH_STEP=OFF` 可整体关闭 |

> OCCT 许可全文：https://github.com/Open-Cascade-SAS/OCCT/blob/master/LICENSE.LGPL_21.txt
> OCCT 通过 `-DWP_OCCT_ROOT=<预编译根目录>` 引入（LGPL 动态链接合规：运行期以 DLL 形式使用，本仓库不静态链 OCCT、不重新分发其源码）。
> OpenCV 通过 `find_package(OpenCV)` 引入；本仓库不打包、不重新分发第三方二进制。

## ② 关联项目

| 项目 | 许可 | 说明 |
|---|---|---|
| **wplite** | MIT | 核心 UI 框架（本仓库的依赖，通过 `WPLITE_DIR` 引入） |

---

## 本项目代码的使用

本仓库以 [MIT 许可](LICENSE) 发布。上面列出的第三方项目版权归各自作者所有。
本仓库代码由 AI 生成（AI-generated），详见 README 顶部的免责声明。
若未来引入任何第三方库，必须在此文件追加条目（名称、版本、许可、用途、许可全文链接）。
