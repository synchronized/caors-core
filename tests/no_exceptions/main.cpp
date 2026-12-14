// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/base/config.h"
#include "caors/containers/vector.h"
#include "caors/core/byte_buffer.h"
#include "caors/execution/manual_executor.h"
#include "caors/memory.h"

static_assert(!CAORS_HAS_EXCEPTIONS);

namespace {
caors::task<bool> observe_cancel(caors::unique_operation<void> operation) {
  auto outcome = co_await std::move(operation).observe();
  co_return !outcome && outcome.error().code == caors::operation_errc::cancelled;
}
}

int main() {
  caors::tracking_resource resource{&caors::default_resource()};
  caors::memory_budget budget{32};
  {
    caors::vector<int> values{caors::allocator<int>{resource}};
    values.push_back(42);
    auto copy = values;
    if (copy.front() != 42 || copy.get_allocator().resource() != &caors::default_resource())
      return 1;
    caors::byte_buffer temporary{resource};
    temporary.resize(2);
    if (std::move(temporary).freeze())
      return 5;
    caors::byte_buffer bytes{budget};
    if (!bytes.try_reserve(32) || bytes.try_reserve(64))
      return 2;
    bytes.resize(2);
    auto frozen = std::move(bytes).freeze();
    if (!frozen || !frozen->slice(1, 1) || frozen->slice(2, 1) || budget.used() != 32)
      return 3;
  }
  if (budget.used() || resource.statistics().bytes_in_use)
    return 4;

  caors::async_runtime runtime{{resource}};
  caors::manual_executor executor{1, 1};
  auto pair = caors::make_unique_completion(runtime);
  if (!pair)
    return 6;
  auto work = runtime.root_scope().spawn(observe_cancel(std::move(pair->second)),
                                         caors::executor_ref{executor});
  // 续体席位已预备。登记、撤回和终态交付不能再依赖运行时资源分配。
  const auto allocations = resource.statistics().allocation_count;
  if (!work || executor.poll() != 1 || !work->request_cancel() || executor.poll() != 1)
    return 7;
  auto observed = std::move(*work).try_get();
  runtime.close();
  if (!observed || !*observed || runtime.drained() || !pair->first.try_set_cancelled() ||
      !runtime.drained())
    return 8;
  if (resource.statistics().allocation_count != allocations)
    return 9;
}
