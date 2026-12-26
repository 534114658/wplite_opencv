# 第三方声明 / THIRD-PARTY NOTICES

本仓库（wplite_opencv）的源码为原创实现，未复制任何第三方项目的源代码。
它依赖的第三方组件如下：

## ① 编译期第三方依赖

| 组件 | 许可 | 用途 |
|---|---|---|
| **OpenCV 5.x** | Apache License 2.0 | 图像容器 `cv::Mat`、图像编解码（imgcodecs）、图像处理（imgproc） |

> OpenCV 许可全文：https://github.com/opencv/opencv/blob/4.x/LICENSE
> OpenCV 通过 `find_package(OpenCV)` 引入；本仓库不打包、不重新分发 OpenCV 二进制。
> （3D / CAD / OCCT 相关内容已拆到 wplite_3d 仓库。）

## ② 关联项目

| 项目 | 许可 | 说明 |
|---|---|---|
| **wplite** | MIT | 核心 UI 框架（本仓库的依赖，通过 `WPLITE_DIR` 引入） |

---

## 本项目代码的使用

本仓库以 [MIT 许可](LICENSE) 发布。上面列出的第三方项目版权归各自作者所有。
本仓库代码由 AI 生成（AI-generated），详见 README 顶部的免责声明。
若未来引入任何第三方库，必须在此文件追加条目（名称、版本、许可、用途、许可全文链接）。
