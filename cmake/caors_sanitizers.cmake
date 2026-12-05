# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 独立的测试 DLL 也需要在编译和链接阶段使用与宿主一致的 ASan 配置。
function(caors_target_asan target scope)
  if(CAORS_ENABLE_ASAN)
    target_compile_options(${target} ${scope}
      "$<$<COMPILE_LANG_AND_ID:CXX,Clang,GNU>:-fsanitize=address;-fno-omit-frame-pointer>")
    target_link_options(${target} ${scope}
      "$<$<LINK_LANG_AND_ID:CXX,Clang,GNU>:-fsanitize=address>")
  endif()
endfunction()
