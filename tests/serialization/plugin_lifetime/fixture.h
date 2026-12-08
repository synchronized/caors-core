// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid.h"

namespace caors::meta {
class registry_builder;
}

inline constexpr auto save_guid = caors::guid::literal("6beb229c-99bf-498c-ab2e-eb330e264d68");

enum class load_event {
  entered,
  setter_finished,
  object_destroyed,
  generation_destroyed,
  unloaded
};
struct load_observer {
  void* context;
  void (*notify)(void*, load_event, int) noexcept;
};

#if defined(CAORS_SAVE_PLUGIN_EXPORT) && defined(_WIN32)
#define SAVE_PLUGIN_API __declspec(dllexport)
#elif defined(CAORS_SAVE_PLUGIN_EXPORT)
#define SAVE_PLUGIN_API __attribute__((visibility("default")))
#else
#define SAVE_PLUGIN_API
#endif

// 宿主和插件使用同一工具链和共享 Runtime，此入口仅供本测试使用。
extern "C" SAVE_PLUGIN_API bool register_save(caors::meta::registry_builder&, load_observer);
