// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "player_traits.h"

// 只写业务声明的翻译单元不需要加载标准类型表或查询函数。
static_assert(caors::type_declaration_traits<game::player>::value.name == "game.player");
