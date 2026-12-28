# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT caors_target_SYSTEM STREQUAL "Emscripten")
  return()
endif()
add_subdirectory(../no_exceptions no-exceptions)
add_subdirectory(../async/frame async-frame)
add_subdirectory(../jobs/admission jobs-admission)
add_executable(caors_web_protocol_test
  ../memory/allocator/propagation_test.cpp
  ../memory/debug_tracking/observer_test.cpp
  ../containers/slot_map/slot_map_test.cpp
  ../math/basic/checked_normalize_test.cpp
  ../math/basic/checked_projection_test.cpp
  ../memory/pool_trim/pool_trim_test.cpp
  ../memory/backend/tag_counter_test.cpp
  ../core/byte_buffer/byte_buffer_test.cpp
  ../core/byte_buffer/byte_writer_test.cpp
  ../data/value/patch_test.cpp
  ../version/version_test.cpp
  ../async/runtime/budget_test.cpp
  ../async/runtime/continuation_drain_test.cpp
  ../async/runtime/frame_resource_test.cpp
  ../async/runtime/outcome_test.cpp
  ../async/runtime/runtime_test.cpp
  ../async/runtime/timer_test.cpp
  ../async/runtime/when_test.cpp
  ../async/runtime/write_completion_test.cpp
  ../diagnostics/counter/counter_test.cpp
  ../diagnostics/logger/logger_test.cpp
  ../diagnostics/trace/trace_test.cpp
  ../events/dispatcher/dispatcher_test.cpp
  ../integration/memory_containers/memory_containers_test.cpp
  ../integration/events_async/events_async_test.cpp
  ../integration/events_execution/events_execution_test.cpp
  ../execution/manual_executor/lane_contract_test.cpp
  ../jobs/scheduler/baseline_test.cpp
  ../jobs/scheduler/binding_test.cpp
  ../jobs/scheduler/joined_test.cpp
  ../jobs/scheduler/domains_test.cpp
  ../jobs/scheduler/manual_drive_test.cpp
  ../jobs/scheduler/scheduler_test.cpp
  ../serialization/messagepack/map_key_test.cpp
  ../serialization/value/yaml_document_test.cpp
  ../serialization/value/yaml_value_test.cpp
  ../serialization/value/yaml_syntax_test.cpp
  ../serialization/value/path_codec_test.cpp
  ../serialization/value/format_limits_test.cpp
  ../serialization/value/canonical_test.cpp
  ../serialization/value/reference_graph_test.cpp
  ../serialization/value/record_migration_test.cpp
  ../serialization/value_depth/record_depth_test.cpp
  ../platform/system/environment_test.cpp
  ../platform/system/system_test.cpp
  ../memory/virtual_arena/virtual_arena_test.cpp
  ../platform/system/virtual_memory_test.cpp
  platform_test.cpp)
caors_set_target_folder(caors_web_protocol_test Tests/Web)
target_link_libraries(caors_web_protocol_test PRIVATE caors::caors Catch2::Catch2WithMain)
caors_target_compile_warnings(caors_web_protocol_test)
# Debug 下 256 层嵌套值会同时消耗 Wasm 线性栈和 Node 执行栈。只调整协议测试进程。
target_link_options(caors_web_protocol_test PRIVATE
  "$<$<CONFIG:Debug>:-sSTACK_SIZE=1048576>"
  "$<$<CONFIG:Debug>:-sSTACK_OVERFLOW_CHECK=2>")
if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND CMAKE_CROSSCOMPILING_EMULATOR)
  list(GET CMAKE_CROSSCOMPILING_EMULATOR 0 protocol_emulator)
  get_filename_component(protocol_emulator_name "${protocol_emulator}" NAME_WE)
  if(protocol_emulator_name STREQUAL "node" AND
     NOT CMAKE_CROSSCOMPILING_EMULATOR MATCHES "--stack[-_]size")
    set_property(TARGET caors_web_protocol_test APPEND PROPERTY
      CROSSCOMPILING_EMULATOR "--stack-size=4096")
  endif()
endif()
add_test(NAME caors.web.protocol COMMAND caors_web_protocol_test)
caors_configure_test(caors.web.protocol PROJECT caors MODULES web TYPE integration RISKS lifetime)
set_tests_properties(caors.web.protocol PROPERTIES TIMEOUT 90)

# 独立进程注入标准库分配失败，避免影响协议用例和 Catch2。
add_executable(caors_web_float_allocation_test float_allocation_test.cpp)
caors_set_target_folder(caors_web_float_allocation_test Tests/Web)
target_link_libraries(caors_web_float_allocation_test PRIVATE caors::caors)
add_test(NAME caors.web.float_allocation COMMAND caors_web_float_allocation_test)
caors_configure_test(caors.web.float_allocation PROJECT caors MODULES web TYPE contract RISKS allocation)

# 仅在该静态宿主链接时拦截原生分配，生产 Runtime 不提供故障注入接口。
add_executable(caors_web_heap_allocation_test heap_allocation_test.cpp)
caors_set_target_folder(caors_web_heap_allocation_test Tests/Web)
target_link_libraries(caors_web_heap_allocation_test PRIVATE caors::memory caors::identity)
target_link_options(caors_web_heap_allocation_test PRIVATE "-Wl,--wrap=posix_memalign")
add_test(NAME caors.web.heap_allocation COMMAND caors_web_heap_allocation_test)
caors_configure_test(caors.web.heap_allocation PROJECT caors MODULES web memory TYPE contract RISKS allocation)

add_executable(caors_web_browser_smoke browser_smoke.cpp)
caors_set_target_folder(caors_web_browser_smoke Tests/Web)
target_link_libraries(caors_web_browser_smoke PRIVATE caors::caors)
caors_target_compile_warnings(caors_web_browser_smoke)
target_link_options(caors_web_browser_smoke PRIVATE
  "-sENVIRONMENT=web" "-sALLOW_MEMORY_GROWTH=1" "-sNO_EXIT_RUNTIME=1")
set_target_properties(caors_web_browser_smoke PROPERTIES SUFFIX ".js")
configure_file(browser.html browser.html COPYONLY)
