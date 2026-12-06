# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.20)
project(caors_p11_probe LANGUAGES CXX)

enable_testing()
add_executable(p11_probe vm_probe.cpp)
target_compile_features(p11_probe PRIVATE cxx_std_20)
if(MSVC)
  target_compile_options(p11_probe PRIVATE /utf-8)
endif()
add_test(NAME platform.p11 COMMAND p11_probe)
