// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_buffer.h"
#include "caors/core/byte_writer.h"
#include "caors/core/diagnostic_report.h"
#include "caors/core/owned_object.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

namespace {
struct first {
  int x = 1;
};
struct view {
  int y = 2;
};
struct object : first, view {
  explicit object(int& count) : count(count) {}
  ~object() { ++count; }
  int& count;
};
} // namespace

int main() {
  caors::diagnostic_report report;
  const caors::error failure{caors::errc::invalid_argument};
  if (failure.ok() || !failure.failed() || !report.append_message(failure, "invalid"))
    return 9;
  caors::result<void, caors::diagnostic_report> checked{caors::unexpected{report}};
  if (checked || checked.ok() || !checked.failed() || checked.error().at(0)->message != "invalid")
    return 10;
  caors::memory_budget budget{8};
  caors::shared_byte_buffer slice;
  {
    caors::byte_buffer bytes{budget};
    if (!bytes.try_reserve(8) || bytes.try_reserve(9))
      return 2;
    bytes.push_back(std::byte{42});
    auto frozen = std::move(bytes).freeze();
    if (!frozen)
      return 3;
    slice = frozen->slice(0, 1).value();
  }
  if (budget.used() != 8 || slice.view().front() != std::byte{42})
    return 4;
  slice = {};
  if (budget.used() != 0)
    return 5;
  {
    auto writer = caors::byte_writer::create(8, &budget);
    if (!writer)
      return 6;
    writer->writable()[0] = std::byte{7};
    auto data = std::move(*writer).finish(1);
    if (!data || data->view().size() != 1 || data->view()[0] != std::byte{7})
      return 7;
  }
  if (budget.used() != 0)
    return 8;

  int destructions = 0;
  auto owner = caors::make_owned_as<view, object>(destructions);
  if (!owner || owner->y != 2)
    return 1;
  owner.reset();
  return destructions == 1 ? 0 : 1;
}
