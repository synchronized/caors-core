// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/core/byte_writer.h"
#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"

#include <memory_resource>

namespace {
caors::task<int> switch_once(caors::frame_resource,
                                    caors::executor_ref target,
                                    caors::shared_operation<int> input) {
  if (co_await caors::schedule_on{target})
    co_return *(co_await input);
  co_return 0;
}

caors::task<std::byte> read_byte(caors::shared_operation<caors::shared_byte_buffer> input) {
  const auto payload = co_await input;
  co_return payload->view().front();
}

bool cancel_read() {
  using namespace caors;
  memory_budget budget{8};
  manual_executor queue{1, 1};
  async_runtime runtime;
  auto writer = byte_writer::create(8, &budget);
  auto read = make_completion<shared_byte_buffer>(runtime);
  if (!writer || !read)
    return false;
  auto waiter = runtime.root_scope().spawn(read_byte(read->second), executor_ref{queue});
  if (!waiter || queue.poll() != 1 || !waiter->request_cancel() || queue.poll() != 1 ||
      !waiter->cancelled() || read->second.ready() || budget.used() != 8)
    return false;
  runtime.close();
  queue.close();
  if (runtime.drained() || writer->writable().size() != 8)
    return false;
  // 等待已撤回，只有生产者确认停止写入后才可回收预算。
  if (std::move(*writer).finish(caors::unexpected{caors::error{caors::errc::cancelled}}))
    return false;
  return read->first.try_set_cancelled() && runtime.drained() && !budget.used();
}

bool consume_source() {
  using namespace caors;
  memory_budget budget{8};
  manual_executor queue{1, 0};
  async_runtime runtime;
  auto completion = make_completion<int>(runtime);
  if (!completion)
    return false;
  std::byte copied{};
  {
    auto writer = byte_writer::create(8, &budget);
    if (!writer)
      return false;
    writer->writable()[1] = std::byte{42};
    auto bytes = std::move(*writer).finish(2);
    if (!bytes)
      return false;
    auto source = bytes->slice(1, 1);
    if (!source || !queue.try_post(work_item{[data = std::move(*source), &copied]() noexcept {
          copied = data.view().front();
        }}))
      return false;
  }
  // 工作项独占最后一个切片。源已读完时即可释放，独立操作仍可处于待完成状态。
  if (budget.used() != 8 || queue.poll_n(1) != 1 || copied != std::byte{42} || budget.used() ||
      completion->second.ready() || runtime.drained())
    return false;
  return completion->first.try_set_value(1) && completion->second.ready() && runtime.drained();
}
} // namespace

int main() {
  if (!cancel_read() || !consume_source())
    return 2;
  using namespace caors;
  manual_executor start{1, 0}, target{0, 1};
  std::pmr::unsynchronized_pool_resource frames;
  caors::async_runtime runtime;
  auto input = caors::make_completion<int>(runtime);
  if (!input)
    return 1;
  auto joined = runtime.root_scope().spawn(switch_once(frames, executor_ref{target}, input->second),
                                           executor_ref{start});
  if (!joined || start.poll() != 1 || target.poll() != 1 || joined->ready() ||
      !input->first.try_set_value(9) || target.poll() != 1)
    return 1;
  if (!runtime.drained() || std::move(*joined).get() != 9)
    return 1;
  manual_executor jobs_queue{1, 2};
  caors::jobs::scheduler scheduler{executor_ref{jobs_queue}};
  int value{};
  auto run = caors::jobs::parallel_for(scheduler, 1, 1, [&](std::size_t) noexcept { value = 42; });
  if (!run)
    return 1;
  auto observed =
      runtime.root_scope().spawn(caors::integration::await_job(*run), executor_ref{jobs_queue});
  if (!observed)
    return 1;
  while (!runtime.drained() || !scheduler.drained())
    jobs_queue.poll();
  return std::move(*observed).get() == caors::jobs::job_status::succeeded && value == 42 ? 0 : 1;
}
