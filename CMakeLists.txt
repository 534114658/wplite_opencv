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
# 可选依赖：OCCT（STEP 读取 / 程序化建模）
#   -DWP_WITH_STEP=OFF：完全不编译 step_io / stool_model / step_demo
#   -DWP_OCCT_ROOT=<根目录>：OCCT 预编译包（github Open-Cascade-SAS/OCCT releases，
#     "occt-combined-release-no-pch.zip"，解压后的 opencascade-*-vc14-64 目录）
# ============================================================
option(WP_WITH_STEP "启用 STEP 支持（OCCT）" ON)
set(WP_OCCT_ROOT "" CACHE PATH "OCCT 预编译根目录（含 inc/ 与 win64/vc14）")
if(WP_WITH_STEP)
  if(NOT WP_OCCT_ROOT)
    foreach(_cand
        "E:/code/deps/opencascade-8.0.2-vc14-64"
        "C:/OCCT/opencascade-8.0.2-vc14-64"
        "${CMAKE_CURRENT_SOURCE_DIR}/../deps/opencascade-8.0.2-vc14-64")
      if(EXISTS "${_cand}/inc/Standard.hxx")
        set(WP_OCCT_ROOT "${_cand}" CACHE PATH "OCCT 预编译根目录" FORCE)
        break()
      endif()
    endforeach()
  endif()
  if(NOT EXISTS "${WP_OCCT_ROOT}/inc/Standard.hxx")
    message(FATAL_ERROR "WP_WITH_STEP=ON 但找不到 OCCT（${WP_OCCT_ROOT}/inc/Standard.hxx 不存在）。"
            "请 -DWP_OCCT_ROOT=<OCCT 预编译根目录>，或 -DWP_WITH_STEP=OFF。")
  endif()
  set(WP_OCCT_INC "${WP_OCCT_ROOT}/inc")
  set(WP_OCCT_LIB "${WP_OCCT_ROOT}/win64/vc14/lib")
  set(WP_OCCT_BIN "${WP_OCCT_ROOT}/win64/vc14/bin")
  # STEP 读取 + 三角化 + 程序化建模（box/cylinder/fillet/fuse/cut）所需的最小库集
  # （OCCT 8.x：STEP 各库合并进 TKDESTEP）
  set(WP_OCCT_LIBS
      TKDESTEP TKXSBase
      TKFillet TKBO TKBool TKPrim TKMesh TKShHealing TKTopAlgo TKBRep
      TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath TKernel)
  message(STATUS "OCCT: ${WP_OCCT_ROOT}")
endif()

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

if(WP_WITH_STEP)
  target_sources(wplite_opencv PRIVATE
    src/step/step_io.cpp
    src/step/stool_model.cpp
  )
  target_include_directories(wplite_opencv PUBLIC ${WP_OCCT_INC})
  target_link_directories(wplite_opencv PUBLIC ${WP_OCCT_LIB})
  target_link_libraries(wplite_opencv PUBLIC ${WP_OCCT_LIBS})
  target_compile_definitions(wplite_opencv PUBLIC WP_WITH_STEP=1)
endif()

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

# ============================================================
# 示例 4：STEP 显示（OCCT 读入 → 三角化 → 点云预览；P2 起换 MeshView）
# ============================================================
if(WP_WITH_STEP)
  add_executable(step_demo WIN32 apps/step-demo/main.cpp)
  target_link_libraries(step_demo PRIVATE wplite_opencv)
  wp_embed_layout(step_demo stepdemo kLayoutXml
    ${CMAKE_CURRENT_SOURCE_DIR}/apps/step-demo/layout.xml)
  target_include_directories(step_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)

  # 运行期 DLL：按依赖闭包拷贝（dumpbin 实测）。
  # 注意：TKDESTEP 会拖 TKXCAF→TKCAF→TKService/TKV3d，而 TKService/TKOpenGl 一族
  # 依赖 freetype/FreeImage/ffmpeg/openvr —— 少一个都起不来（实测踩过：弹 4 个缺 DLL 框）。
  set(WP_OCCT_RUNTIME_DLLS
      TKDESTEP TKDE TKXSBase TKCAF TKCDF TKLCAF TKVCAF TKXCAF TKService TKV3d TKHLR
      TKFillet TKBO TKBool TKPrim TKMesh TKShHealing TKTopAlgo TKBRep
      TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath TKernel)
  set(WP_OCCT_3RDPARTY "${WP_OCCT_ROOT}/../3rdparty-vc14-64")
  foreach(_d ${WP_OCCT_RUNTIME_DLLS})
    add_custom_command(TARGET step_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WP_OCCT_BIN}/${_d}.dll" "$<TARGET_FILE_DIR:step_demo>")
  endforeach()
  foreach(_f
      "freetype-2.13.3-x64/bin/freetype.dll"
      "freeimage-3.18.0-x64/bin/FreeImage.dll"
      "ffmpeg-3.3.4-64/bin/avcodec-57.dll"
      "ffmpeg-3.3.4-64/bin/avformat-57.dll"
      "ffmpeg-3.3.4-64/bin/avutil-55.dll"
      "ffmpeg-3.3.4-64/bin/swscale-4.dll"
      "openvr-1.14.15-64/bin/win64/openvr_api.dll"
      "jemalloc-vc14-64/bin/jemalloc.dll"
      "tbb-2021.13.0-x64/bin/tbb12.dll")
    add_custom_command(TARGET step_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WP_OCCT_3RDPARTY}/${_f}" "$<TARGET_FILE_DIR:step_demo>")
  endforeach()

  # 命令行自测（不走 UI）：生成胶凳 STEP → 读回 → 打印统计
  # （与 step_demo 同一个输出目录，运行时 DLL 已就位，无需再拷）
  add_executable(step_selftest apps/step-selftest/main.cpp)
  target_link_libraries(step_selftest PRIVATE wplite_opencv)
endif()
