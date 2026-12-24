# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

function(background_probe target operation)
  set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  target_compile_features(${target} PRIVATE cxx_std_20)
  target_include_directories(${target} PRIVATE "${dir}")
  if(EMSCRIPTEN)
    add_executable(${target}_worker "${dir}/dispatch.cpp" "${operation}")
    target_compile_features(${target}_worker PRIVATE cxx_std_20)
    target_include_directories(${target}_worker PRIVATE "${dir}")
    target_link_options(${target}_worker PRIVATE --no-entry -sENVIRONMENT=worker -sSINGLE_FILE=1
      -sALLOW_MEMORY_GROWTH=1 -sABORTING_MALLOC=0 -sEXPORTED_FUNCTIONS=_malloc,_free,_dispatch,_release_result
      --pre-js "${dir}/worker.js")
    set_property(TARGET ${target}_worker APPEND PROPERTY LINK_DEPENDS "${dir}/worker.js")
    add_dependencies(${target} ${target}_worker)
    target_link_options(${target} PRIVATE -sALLOW_MEMORY_GROWTH=1 -sSINGLE_FILE=1)
    target_compile_definitions(${target} PRIVATE PROBE_URL="${target}_worker.js")
  else()
    find_package(caors CONFIG REQUIRED COMPONENTS execution)
    target_link_libraries(${target} PRIVATE caors::execution)
    target_sources(${target} PRIVATE "${operation}")
  endif()
endfunction()
