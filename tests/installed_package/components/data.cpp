// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/builder.h"
#include "caors/data/identified_sequence.h"
#include "caors/data/patch.h"

#include <array>

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

int main() {
  using namespace caors;
  identified_sequence<int> items;
  constexpr auto id = caors::guid::literal("b07ce239-9bf1-462b-ae67-ef220b495935");
  if (!items.emplace(0, id, 7) || !items.find(id) || *items.find(id) != 7)
    return 1;
  if (value::text("\xc2") || value::record({}, std::array{record_field{"\xff", value{}}}))
    return 1;
  auto sequence = value_builder{}.sequence(sequence_mode::identified).build();
  if (!sequence)
    return 1;
  auto insert = make_sequence_insert(*sequence, {sequence_anchor_kind::end}, {id, value{7}});
  if (!insert || insert->index != 0)
    return 1;
  auto filled = apply_patch(*sequence, value_patch{{{}, *insert}});
  if (!filled || !make_sequence_move(*filled, id, {sequence_anchor_kind::begin}))
    return 1;
  const auto before = value::text("start").value();
  const auto after = value::text("finish").value();
  const auto patch = diff(before, after, diff_limits{32});
  if (!patch)
    return 1;
  const auto output = apply_patch(before, *patch);
  return output && *output == after ? 0 : 1;
}
