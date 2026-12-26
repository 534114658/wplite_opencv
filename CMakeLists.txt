cmake_minimum_required(VERSION 3.20)
project(wplite_opencv VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(MSVC)
  add_compile_options(/utf-8 /permissive- /W4 /wd4100 /MP)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# ============================================================
# 依赖：wplite 核心库
#   默认取并列目录 ../wplite；也可 -DWPLITE_DIR=<路径> 指定。
#   两个仓库克隆到并列目录即可直接配置：
#     <any>/wplite/
#     <any>/wplite_opencv/
# ============================================================
set(WPLITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../wplite" CACHE PATH "wplite 仓库根目录（含 CMakeLists.txt）")
if(NOT EXISTS "${WPLITE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "找不到 wplite 仓库：${WPLITE_DIR}。请把 wplite 与 wplite_opencv 克隆到并列目录，或 -DWPLITE_DIR=<路径>。")
endif()
# 本仓库只链 wplite 的库，不构建它自己的 demo
set(WPLITE_BUILD_DEMOS OFF CACHE BOOL "构建 wplite 自己的示例程序（本仓库设为 OFF）" FORCE)
add_subdirectory("${WPLITE_DIR}" "${CMAKE_BINARY_DIR}/wplite")
# 布局内嵌助手：CMake 的 function 作用域不跨目录，显式 include wplite 里的同一份实现
include("${WPLITE_DIR}/cmake/wp_embed_layout.cmake")

# ============================================================
# 依赖：OpenCV（必需）
#   -DWP_OPENCV_DIR=<含 OpenCVConfig.cmake 的 build 目录>
#   或让 CMake 自行查找（OpenCV_DIR / CMAKE_PREFIX_PATH / 系统安装）
# ============================================================
set(WP_OPENCV_DIR "" CACHE PATH "OpenCV build/install 目录（含 OpenCVConfig.cmake）")
if(WP_OPENCV_DIR)
  set(OpenCV_DIR "${WP_OPENCV_DIR}")
endif()
find_package(OpenCV REQUIRED)
message(STATUS "OpenCV: ${OpenCV_VERSION}")

# ============================================================
# wplite_opencv：图像/视觉扩展库（依赖 OpenCV，独立成库）
# ============================================================
add_library(wplite_opencv STATIC
  src/opencv/mat_image.cpp
  src/opencv/image_io.cpp
  src/opencv/basic_ops.cpp
  src/opencv/vision_measure.cpp
  src/opencv/pointcloud_io.cpp
)
target_include_directories(wplite_opencv PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src          # "opencv/xxx.h"
  ${OpenCV_INCLUDE_DIRS})
target_link_libraries(wplite_opencv PUBLIC wplite ${OpenCV_LIBS})
target_compile_definitions(wplite_opencv PUBLIC WP_WITH_OPENCV=1)
set_property(TARGET wplite_opencv PROPERTY FOLDER "framework")

# ============================================================
# 示例 1：图像显示（ImageView / BGRA 上屏 / 缩放平移 / 命令行传图片路径）
# ============================================================
add_executable(image_demo WIN32 apps/image-demo/main.cpp)
target_link_libraries(image_demo PRIVATE wplite_opencv)
wp_embed_layout(image_demo imagedemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/image-demo/layout.xml)

# ============================================================
# 示例 2：Vision Demo（六页算法 + ROI 交互 + 右键菜单）
# ============================================================
add_executable(vision_demo WIN32 apps/vision-demo/main.cpp)
target_link_libraries(vision_demo PRIVATE wplite_opencv)
wp_embed_layout(vision_demo visiondemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/vision-demo/layout.xml)

# ============================================================
# 示例 3：点云读取（PLY / PCD → PointCloudView）
# ============================================================
add_executable(pointcloud_demo WIN32 apps/pointcloud-demo/main.cpp)
target_link_libraries(pointcloud_demo PRIVATE wplite_opencv)
wp_embed_layout(pointcloud_demo pointclouddemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/pointcloud-demo/layout.xml)

# 三个 demo 共用 apps/common 下的 app_args.h（--layout= / --theme= 解析）
foreach (demo_target image_demo vision_demo pointcloud_demo)
  target_include_directories(${demo_target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)
endforeach()
