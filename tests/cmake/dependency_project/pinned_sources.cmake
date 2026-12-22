# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 只验证配置与路径选择。用最小归档模拟较新版本，不下载或编译上游代码。
set(pinned_root "${CMAKE_CURRENT_BINARY_DIR}/pinned")
caors_configure_dependencies(ROOT "${pinned_root}" OFFLINE ON TIMEOUT 0)
function(pin_fixture package version output)
  string(TOLOWER "${package}" name)
  set(root "${pinned_root}")
  set(input "${root}/input/${name}")
  file(MAKE_DIRECTORY "${root}/archives" "${input}/pkg")
  foreach(path IN LISTS ARGN)
    file(WRITE "${input}/pkg/${path}" "// ${package} ${version}")
  endforeach()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cfz "${input}/pkg.tar.gz" --format=gnutar pkg
    WORKING_DIRECTORY "${input}" COMMAND_ERROR_IS_FATAL ANY)
  file(SHA256 "${input}/pkg.tar.gz" digest)
  file(COPY_FILE "${input}/pkg.tar.gz" "${root}/archives/${name}-${digest}.tar.gz")
  set(cache_args "")
  if(COMMAND caors_export_dependency_manifest)
    set(cache_args CACHE_NAME "${name}")
  endif()
  caors_declare_dependency("${package}" ${cache_args} VERSION "${version}"
    URL "https://example.invalid/${name}.tar.gz" SHA256 "${digest}")
  set(${output} "${root}/sources/${name}/${digest}" PARENT_SCOPE)
endfunction()

pin_fixture(Catch2 3.16.0 catch_dir extras/catch_amalgamated.cpp extras/catch_amalgamated.hpp LICENSE.txt)
pin_fixture(ctrack 1.2.0 ctrack_dir include/ctrack.hpp LICENSE)
