# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(background_probe LANGUAGES NONE)
# 单独安装实验，不改变常规 CAORS 安装包。
# 先将本目录安装到独立前缀，再单独配置 consumer，传入 BackgroundProbe_DIR。
# Native 还需通过 CMAKE_PREFIX_PATH 指定 CAORS 安装前缀，构建后运行 CTest。
# Web 使用 Emscripten 工具链，将 consumer 安装到静态站点目录并通过 HTTP 访问 index.html。
# 预期页面显示 PASS。操作仅支持 1 MiB 内的定长原地变换，宿主负责持续 poll 至排空。
install(FILES BackgroundProbeConfig.cmake service.h native.h web.h worker.js dispatch.cpp
        DESTINATION lib/cmake/BackgroundProbe)
