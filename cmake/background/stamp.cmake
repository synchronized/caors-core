# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

file(SHA256 "${worker}" digest)
set(asset "${name}.${digest}.js")
file(MAKE_DIRECTORY "${out}")
get_filename_component(dir "${worker}" DIRECTORY)
file(COPY_FILE "${worker}" "${dir}/${asset}" ONLY_IF_DIFFERENT)
file(CONFIGURE OUTPUT "${out}/path.cpp" CONTENT [=[
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/background/compute_module.h>

namespace caors::background::detail {
const char* worker_path(worker_key<"@name@">) noexcept { return "@asset@"; }
}
]=] @ONLY)
file(CONFIGURE OUTPUT "${out}/asset.txt" CONTENT "@asset@" @ONLY)
