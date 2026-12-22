# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 仅复制已归入 Base 的生产文件。编译器看不到其余 CAORS 头，链接器也不加载 Runtime。
set(isolated "${CMAKE_CURRENT_BINARY_DIR}/isolated")
foreach(header IN ITEMS assert clock config error export result sha256)
  configure_file("${CAORS_ROOT_DIR}/include/caors/base/${header}.h"
                 "${isolated}/include/caors/base/${header}.h" COPYONLY)
endforeach()
add_executable(caors_base_primitives_test main.cpp)
caors_set_target_folder(caors_base_primitives_test Tests/Base)
foreach(source IN ITEMS assert error sha256)
  configure_file("${CAORS_ROOT_DIR}/src/caors/base/${source}.cpp" "${isolated}/${source}.cpp" COPYONLY)
  target_sources(caors_base_primitives_test PRIVATE "${isolated}/${source}.cpp")
endforeach()
target_compile_features(caors_base_primitives_test PRIVATE cxx_std_20)
caors_target_asan(caors_base_primitives_test PRIVATE)
target_include_directories(caors_base_primitives_test PRIVATE "${isolated}/include")
target_compile_definitions(caors_base_primitives_test PRIVATE CAORS_STATIC_DEFINE)
target_compile_options(caors_base_primitives_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8;/EHsc>")
add_test(NAME caors.base.primitives COMMAND caors_base_primitives_test)
caors_configure_test(caors.base.primitives PROJECT caors MODULES base TYPE unit)
