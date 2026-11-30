// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <memory_resource>
#include <string>
#include <utility>
#include <vector>

namespace pmr_probe {

using rows = std::pmr::vector<std::pair<std::pmr::string, std::pmr::string>>;

#if defined(_WIN32)
#if defined(CAORS_PMR_PROBE_BUILD)
__declspec(dllexport)
#else
__declspec(dllimport)
#endif
#else
__attribute__((visibility("default")))
#endif
rows make_rows(std::pmr::memory_resource& resource);

} // namespace pmr_probe
