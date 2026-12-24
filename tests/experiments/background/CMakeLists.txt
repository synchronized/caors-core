# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(background_probe LANGUAGES NONE)
# 单独安装实验，不改变常规 CAORS 安装包。
# 先将本目录安装到独立前缀，再单独配置 consumer，传入 BackgroundProbe_DIR。
# 两端需用 caors_DIR 指定相应平台的 CAORS 安装配置目录。Native 构建后运行 CTest。
# Web 使用 Emscripten 工具链，将 consumer 安装到静态站点目录并通过 HTTP 访问 index.html。
# 预期页面显示 PASS。操作的输入和输出上限分别为 16 MiB 和 64 MiB，宿主负责持续 poll 至排空。
install(FILES BackgroundProbeConfig.cmake service.h operation.h async.h native.h web.h worker.js dispatch.cpp
        DESTINATION lib/cmake/BackgroundProbe)
