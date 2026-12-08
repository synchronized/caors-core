// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid.h"

namespace caors::meta {
class registry_builder;
}

inline constexpr auto scene_player_guid =
    caors::guid::literal("77ad1105-5503-4da7-a7a4-12b28733e3d5");

#if defined(CAORS_SCENE_MODULE) && defined(_WIN32)
#define CAORS_SCENE_EXPORT __declspec(dllexport)
#elif defined(CAORS_SCENE_MODULE)
#define CAORS_SCENE_EXPORT __attribute__((visibility("default")))
#else
#define CAORS_SCENE_EXPORT
#endif

// 这个示例的宿主与模块使用相同的 C++ ABI。卸载标记由宿主持有至关闭动态库。
extern "C" CAORS_SCENE_EXPORT bool register_scene(caors::meta::registry_builder&, bool* unloaded);
