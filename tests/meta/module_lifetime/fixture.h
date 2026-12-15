// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/proxy.h"
#include "caors/meta/registry_builder.h"

#include <atomic>
#include <string_view>

namespace caors::meta {
class registry;
}

struct module_category {
  std::string_view text;
};

struct module_capability {
  int value;
};

CAORS_META_DEF_MEM_DISPATCH(module_proxy_value, proxy_value);
using module_proxy_capability =
    caors::meta::cap::proxy::builder::add_convention<module_proxy_value, int() noexcept>::build;

struct module_observation {
  caors::shared_type_key<module_category> category;
  caors::shared_type_key<module_capability> capability;
  caors::shared_type_key<module_proxy_capability> proxy;
  std::atomic<bool> entered{false};
  std::atomic<bool> release{false};
  std::atomic<int> destructions{0};
  std::atomic<int> object_destructions{0};
};

#if defined(CAORS_TEST_MODULE_EXPORTS) && defined(_WIN32)
#define CAORS_TEST_MODULE_API __declspec(dllexport)
#elif defined(CAORS_TEST_MODULE_EXPORTS)
#define CAORS_TEST_MODULE_API __attribute__((visibility("default")))
#else
#define CAORS_TEST_MODULE_API
#endif

// 同一工具链和共享 Runtime 下的测试入口，由宿主拥有草稿与观察数据。
extern "C" CAORS_TEST_MODULE_API bool register_fixture_types(caors::meta::registry_builder& draft,
                                                             module_observation& observation);
