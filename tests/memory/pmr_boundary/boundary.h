// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/string_name.h"
#include "caors/containers/small_vector.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/core/byte_buffer.h"
#include "caors/core/unique_function.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/resource.h"

#include <memory>
#include <memory_resource>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace pmr_probe {

using rows = std::pmr::vector<std::pair<std::pmr::string, std::pmr::string>>;

#if defined(_WIN32)
#if defined(CAORS_PMR_PROBE_BUILD)
#define CAORS_PMR_PROBE_API __declspec(dllexport)
#else
#define CAORS_PMR_PROBE_API __declspec(dllimport)
#endif
#else
#define CAORS_PMR_PROBE_API __attribute__((visibility("default")))
#endif
CAORS_PMR_PROBE_API caors::result<caors::string_name>
intern_name(std::string_view text);
CAORS_PMR_PROBE_API caors::result<caors::memory_tag, std::error_code>
try_tag(std::string_view name);
CAORS_PMR_PROBE_API std::string_view tag_name(caors::memory_tag tag);
CAORS_PMR_PROBE_API void* make_heap_block(std::size_t bytes, caors::memory_tag tag);
CAORS_PMR_PROBE_API caors::shared_byte_buffer make_slice(caors::memory_budget& budget);
CAORS_PMR_PROBE_API rows make_rows(std::pmr::memory_resource& resource);
CAORS_PMR_PROBE_API caors::memory_block make_resource_block(std::pmr::memory_resource& resource);
CAORS_PMR_PROBE_API caors::unique_function<int()>
make_callback(std::pmr::memory_resource& resource, int& destructions);
using caors::allocator;

using text = caors::string;
using entry = std::pair<text, text>;
using allocated_rows = caors::vector<entry>;
using inline_rows = caors::small_vector<entry, 1>;
CAORS_PMR_PROBE_API inline_rows make_inline_rows(std::pmr::memory_resource& resource);
CAORS_PMR_PROBE_API allocated_rows make_allocated_rows(allocator<entry> storage);
CAORS_PMR_PROBE_API allocated_rows make_default_rows();
CAORS_PMR_PROBE_API allocated_rows make_tagged_rows(std::string_view name);

} // namespace pmr_probe
