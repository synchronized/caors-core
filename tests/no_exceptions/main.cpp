// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/async/timer.h"
#include "caors/async/when.h"
#include "caors/base/config.h"
#include "caors/containers/vector.h"
#include "caors/core/byte_buffer.h"
#include "caors/core/unique_function.h"
#include "caors/diagnostics/log_buffer.h"
#include "caors/diagnostics/log_route.h"
#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"
#include "caors/memory.h"

#include <cstdlib>
#include <exception>
#include <string_view>

static_assert(!CAORS_HAS_EXCEPTIONS);

namespace {
caors::task<bool> observe_cancel(caors::unique_operation<void> operation) {
  auto outcome = co_await std::move(operation).observe();
  co_return !outcome && outcome.error().code == caors::operation_errc::cancelled;
}
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view{argv[1]} == "--fatal") {
    std::set_terminate([] { std::_Exit(73); });
    caors::unique_function<void()> empty;
    empty();
    return 1;
  }
  {
    using namespace caors;
    auto buffer = std::make_shared<log_buffer>(1, 32);
    auto route = std::make_shared<log_route>(buffer);
    bound_logger log{"worker", route};
    log.write_text({log_level::info, "job"}, "done");
    if (!route->close() || buffer->close() != 1)
      return 32;
  }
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

  using namespace std::chrono_literals;
  caors::timer_service timers{1};
  caors::async_runtime timed{{.timers = &timers}};
  auto& root = timed.root_scope();
  auto target = caors::executor_ref{executor};
  auto deadline = root.spawn(caors::try_with_timeout(caors::try_sleep_for(1h), 0ms), target);
  if (!deadline || executor.poll() != 1)
    return 10;
  auto expired = std::move(*deadline).try_get();
  if (!expired || *expired || expired->error().code != caors::operation_errc::timed_out)
    return 11;
  auto blocked = root.spawn(caors::try_sleep_for(1h), target);
  if (!blocked || executor.poll() != 1)
    return 12;
  auto shared = caors::make_completion(timed);
  if (!shared)
    return 13;
  std::array list{shared->second};
  auto all = root.spawn(caors::when_all<void>(list), target);
  if (!all || executor.poll() != 1)
    return 14;
  auto full = std::move(*all).try_get();
  if (!full || *full || full->error().submission != caors::submit_error::full)
    return 15;
  if (!blocked->request_cancel() || executor.poll() != 1)
    return 16;
  auto stopped = std::move(*blocked).try_get();
  if (!stopped || *stopped || stopped->error().code != caors::operation_errc::cancelled)
    return 17;
  auto any = root.spawn(caors::when_any<void>(list), target);
  if (!any || executor.poll() != 1 || !any->request_cancel() || executor.poll() != 1)
    return 18;
  auto withdrawn = std::move(*any).try_get();
  if (!withdrawn || *withdrawn || withdrawn->error().code != caors::operation_errc::cancelled ||
      timed.drained() || !shared->first.try_set_value() || !timed.drained())
    return 19;

  // 两个定时席位分别属于外层截止时间和子任务。宿主推动真实到期、撤回及排空。
  caors::timer_service clock{2};
  caors::manual_executor host{1, 2};
  caors::async_runtime owner{{.timers = &clock}};
  auto actual = owner.root_scope().spawn(caors::try_with_timeout(caors::try_sleep_for(1h), 5ms),
                                         caors::executor_ref{host});
  if (!actual)
    return 20;
  const auto limit = caors::timer_service::clock::now() + 2s;
  while (!actual->ready() && caors::timer_service::clock::now() < limit) {
    clock.poll();
    host.poll();
  }
  auto final = std::move(*actual).try_get();
  if (!final || *final || final->error().code != caors::operation_errc::timed_out ||
      !owner.drained())
    return 21;

  caors::jobs::scheduler jobs{caors::jobs::manual_drive};
  caors::jobs::job_graph_builder builder;
  builder.add([](caors::jobs::job_context&) noexcept {});
  auto graph = std::move(builder).build();
  if (!graph)
    return 22;
  auto run = jobs.submit(*graph);
  if (!run)
    return 23;
  caors::async_runtime limited{{.max_active_operations = 1}};
  auto job = limited.root_scope().spawn(caors::integration::try_await_job(*run), target);
  if (!job || executor.poll() != 1)
    return 24;
  auto refused = std::move(*job).try_get();
  if (!refused || *refused || refused->error().submission != caors::submit_error::full ||
      !limited.drained() || jobs.pump(1) != 1 ||
      run->status() != caors::jobs::job_status::succeeded)
    return 25;

  // 不依赖异常处理正常的分片、容量拒绝和协作取消。
  unsigned visited{};
  auto blocks = caors::jobs::make_parallel_for_blocks_graph(
      5, 2, [&](caors::jobs::job_context&, caors::jobs::index_range range) noexcept {
        for (auto i = range.first; i < range.last; ++i)
          visited |= 1u << i;
      });
  if (!blocks)
    return 26;
  auto& scope = limited.root_scope();
  auto owned = caors::integration::submit_job(scope, jobs, *blocks);
  if (!owned)
    return 27;
  auto denied = caors::integration::submit_job(scope, jobs, *graph);
  if (denied || std::get_if<caors::submit_error>(&denied.error()) == nullptr ||
      std::get<caors::submit_error>(denied.error()) != caors::submit_error::full)
    return 28;
  if (jobs.pump(4) != 3 || visited != 31 || !owned->retired.ready() || !limited.drained())
    return 29;
  auto pending = caors::integration::submit_job(scope, jobs, *blocks);
  if (!pending)
    return 30;
  scope.request_cancel();
  if (pending->run.status() != caors::jobs::job_status::cancelled || !pending->retired.ready() ||
      !limited.drained() || !jobs.drained())
    return 31;
}
