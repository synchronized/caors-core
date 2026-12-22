# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 游戏声明头只引入声明、值类型和字符串别名，不链接 CAORS Runtime。
set(isolated "${CMAKE_CURRENT_BINARY_DIR}/isolated/include")
foreach(header IN ITEMS identity/type_declaration identity/type_declaration_traits
                        identity/detail/scalar_declarations identity/detail/standard_declarations
                        containers/string_fwd identity/stable_type_id identity/guid base/error base/export base/result)
  configure_file("${CAORS_ROOT_DIR}/include/caors/${header}.h"
                 "${isolated}/caors/${header}.h" COPYONLY)
endforeach()
add_executable(caors_identity_declaration_test player.cpp traits.cpp)
caors_set_target_folder(caors_identity_declaration_test Tests/Identity)
target_include_directories(caors_identity_declaration_test PRIVATE "${isolated}")
target_compile_features(caors_identity_declaration_test PRIVATE cxx_std_20)
caors_target_asan(caors_identity_declaration_test PRIVATE)
target_compile_definitions(caors_identity_declaration_test PRIVATE CAORS_STATIC_DEFINE)
target_compile_options(caors_identity_declaration_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8;/EHsc>")
add_test(NAME caors.identity.declaration COMMAND caors_identity_declaration_test)
caors_configure_test(caors.identity.declaration PROJECT caors MODULES identity TYPE contract)
