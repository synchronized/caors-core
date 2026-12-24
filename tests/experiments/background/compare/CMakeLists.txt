# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(decode_comparison LANGUAGES CXX)
# 仅用显式提供的 Granit 查看器与对应 stb 头，不拉取依赖，也不参与常规构建。
# 另行配置本目录，指定 BackgroundProbe_DIR、caors_DIR、GRANIT_VIEWER、STB_DIR。
# 用 Release 构建后将输出目录作为 HTTP 站点打开 index.html，页面输出 JSON。
# 每组第 0 项为首次请求，后续 30 项为热态样本。每项为 [端到端毫秒, 收件后处理毫秒]。
# 通用桥启动握手单独计入 init，专用 Worker 在首次请求前创建，冷启动不可直接比较。
if(NOT EMSCRIPTEN OR NOT EXISTS "${GRANIT_VIEWER}/decoder.js" OR NOT EXISTS "${STB_DIR}/stb_image.h")
  message(FATAL_ERROR "对照实验需要 Emscripten、GRANIT_VIEWER 和 STB_DIR")
endif()
find_package(BackgroundProbe CONFIG REQUIRED)
find_package(caors CONFIG REQUIRED COMPONENTS async)
add_executable(bridge host.cpp)
background_probe(bridge 1:1:decode)
target_link_libraries(bridge PRIVATE caors::async)
target_link_options(bridge PRIVATE --no-entry -sMODULARIZE=1 -sEXPORT_NAME=createHost
  -sEXPORTED_RUNTIME_METHODS=HEAPU8 -sEXPORTED_FUNCTIONS=_malloc,_free)

# 三条路径编译相同版本、宏配置与优化级别的解码实现。
add_library(decoder OBJECT "${GRANIT_VIEWER}/image_decoder.cpp")
target_include_directories(decoder PRIVATE "${STB_DIR}")
target_sources(bridge_worker PRIVATE $<TARGET_OBJECTS:decoder>)
target_include_directories(bridge_worker PRIVATE "${STB_DIR}")
foreach(target IN ITEMS direct dedicated)
  add_executable(${target} $<TARGET_OBJECTS:decoder>)
  target_link_options(${target} PRIVATE --no-entry -sALLOW_MEMORY_GROWTH=1 -sSINGLE_FILE=1
    -sEXPORTED_FUNCTIONS=_malloc,_free,_stbi_load_from_memory)
endforeach()
target_link_options(direct PRIVATE -sENVIRONMENT=web -sMODULARIZE=1 -sEXPORT_NAME=createReference
  -sEXPORTED_RUNTIME_METHODS=HEAPU8)
target_link_options(dedicated PRIVATE -sENVIRONMENT=worker --pre-js "${GRANIT_VIEWER}/decoder.js")
set_property(TARGET dedicated APPEND PROPERTY LINK_DEPENDS "${GRANIT_VIEWER}/decoder.js")
configure_file(index.html index.html COPYONLY)
configure_file(compare.js compare.js COPYONLY)
