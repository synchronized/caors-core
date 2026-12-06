# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
get_filename_component(CAORS_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
include("${CAORS_ROOT_DIR}/cmake/caors_dependency_catalog.cmake")
include("${CAORS_ROOT_DIR}/cmake/caors_dependency_cache.cmake")
caors_prepare_source_cache(glm "${CAORS_GLM_URL}" "${CAORS_GLM_SHA256}" "${CAORS_GLM_MARKER}" source_dir)
set(build_dir "${CAORS_ROOT_DIR}/build")
execute_process(COMMAND "${CMAKE_COMMAND}" -G Ninja -S "${source_dir}" -B "${build_dir}/p00-glm-build"
  -DGLM_BUILD_LIBRARY=OFF "-DCMAKE_INSTALL_PREFIX=${build_dir}/p00-glm" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${build_dir}/p00-glm-build" COMMAND_ERROR_IS_FATAL ANY)
