// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/background/service.h"
#include "caors/base/assert.h"
#include "caors/base/config.h"

#include <array>
#include <atomic>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace caors::background {
namespace {
[[noreturn]] void invalid(const char* message) {
#if CAORS_HAS_EXCEPTIONS
  throw std::invalid_argument(message);
#else
  CAORS_FATAL(message);
#endif
}

std::uint64_t next_instance() {
  static std::atomic<std::uint64_t> next{1};
  auto id = next.load(std::memory_order_relaxed);
  while (id && !next.compare_exchange_weak(id, id + 1, std::memory_order_relaxed)) {
  }
  if (!id)
    invalid("background instance exhausted");
  return id;
}
}

struct service::impl {
  struct request {
    ticket id{};
    compute_fn fn{};
    memory_budget::reservation work;
    byte_buffer input{};
    output out;
    bool cancelled{};
    std::optional<caors::submit_error> rejected;
    std::optional<compute_error> error;
    std::atomic<bool> returned{};
  };
  executor_ref executor;
  std::vector<operation> operations;
  memory_budget budget;
  const std::uint64_t instance = next_instance();
  const std::thread::id host = std::this_thread::get_id();
  std::uint64_t sequence{};
  std::array<request, 2> slots{};
  request* active{};
  request* waiting{};
  std::array<std::optional<completion>, 2> ready{};
  std::size_t first{}, count{};
  bool closing{};

  impl(executor_ref ex, std::span<const operation> ops, std::size_t bytes)
      : executor(ex), operations(ops.begin(), ops.end()), budget(bytes) {
    if (operations.empty())
      invalid("empty background operation list");
    for (auto& op : operations) {
      if (!op.key.id || !op.key.version || !op.max_input || !op.max_output || !op.compute)
        invalid("invalid background operation");
      for (auto& previous : operations) {
        if (&previous == &op)
          break;
        if (previous.key.id == op.key.id)
          invalid("duplicate background operation");
      }
    }
  }

  void dispatch(request& r) noexcept {
    active = &r;
    // 执行器可能内联执行。只写回请求，终态统一由宿主发布。
    auto posted = executor.try_post(work_item{[this, &r]() noexcept {
      if (std::this_thread::get_id() == host) {
        r.error = compute_error{compute_errc::wrong_thread};
      } else {
        auto n = r.fn(std::as_const(r.input).view(), r.out.data_.view());
        if (!n)
          r.error = compute_error{compute_errc::operation_failed, caors::submit_error::invalid,
                                  n.error()};
        else if (*n > r.out.data_.size())
          r.error = compute_error{compute_errc::invalid_output};
        else
          r.out.data_.resize_uninitialized(*n);
      }
      // 发布后不再访问请求或服务。宿主取得回执前禁止复用槽位。
      r.returned.store(true, std::memory_order_release);
    }});
    if (!posted)
      r.rejected = posted.error();
  }

  void finish(request& r) noexcept {
    if (r.rejected)
      r.error = compute_error{compute_errc::dispatch, *r.rejected};
    else if (r.cancelled)
      r.error = compute_error{compute_errc::cancelled};
    r.input = byte_buffer{};
    r.work = {};
    if (!closing) {
      auto& record = ready[(first + count) % ready.size()];
      if (r.error)
        record.emplace(completion{r.id, unexpected{*r.error}});
      else
        record.emplace(completion{r.id, std::move(r.out)});
      ++count;
    }
    r.out = output{};
    r.rejected.reset();
    r.error.reset();
    r.cancelled = false;
    r.returned.store(false, std::memory_order_relaxed);
  }
};

service::service(executor_ref ex, std::span<const operation> ops, std::size_t bytes)
    : state_(std::make_unique<impl>(ex, ops, bytes)) {}
service::~service() {
  close();
  poll();
  if (!drained())
    CAORS_FATAL("background service destroyed with work in flight");
}

result<ticket, submit_error> service::try_submit(operation_id key, byte_buffer& input,
                                                 limits cap) noexcept {
  auto& s = *state_;
  if (s.closing)
    return unexpected{submit_error::closed};
  const operation* op = nullptr;
  for (auto& candidate : s.operations)
    if (candidate.key == key) {
      op = &candidate;
      break;
    }
  if (!op)
    return unexpected{submit_error::unknown_operation};
  if (input.empty() || input.size() > op->max_input || !cap.output || cap.output > op->max_output ||
      cap.scratch > std::numeric_limits<std::size_t>::max() - input.capacity())
    return unexpected{submit_error::invalid_size};
  if (s.sequence == UINT64_MAX)
    return unexpected{submit_error::exhausted};
  // 每项在接纳时占用一个完成名额，因此发布阶段无需分配或等待。
  if (s.count + (s.active != nullptr) + (s.waiting != nullptr) >= s.ready.size())
    return unexpected{submit_error::full};
  auto work = s.budget.try_reserve(input.capacity() + cap.scratch);
  if (!work)
    return unexpected{submit_error::budget_exhausted};
  auto charge = s.budget.try_reserve(cap.output);
  if (!charge)
    return unexpected{submit_error::budget_exhausted};
  auto& r = s.slots[s.active == &s.slots[0] ? 1 : 0];
  if (!r.out.data_.try_reserve(cap.output))
    return unexpected{submit_error::out_of_memory};
  r.out.data_.resize_uninitialized(cap.output);
  r.id = {s.instance, ++s.sequence};
  r.fn = op->compute;
  r.work = std::move(work);
  r.out.charge_ = std::move(charge);
  r.input = std::move(input);
  if (s.active)
    s.waiting = &r;
  else
    s.dispatch(r);
  return r.id;
}

bool service::cancel(ticket id) noexcept {
  auto& s = *state_;
  for (auto* r : {s.active, s.waiting}) {
    if (r && r->id == id && !r->cancelled && !r->rejected) {
      r->cancelled = true;
      return true;
    }
  }
  return false;
}

std::size_t service::poll() noexcept {
  auto& s = *state_;
  std::size_t settled = 0;
  if (s.waiting && s.waiting->cancelled) {
    s.finish(*std::exchange(s.waiting, nullptr));
    ++settled;
  }
  if (s.active && (s.active->rejected || s.active->returned.load(std::memory_order_acquire))) {
    s.finish(*std::exchange(s.active, nullptr));
    ++settled;
    if (s.waiting)
      s.dispatch(*std::exchange(s.waiting, nullptr));
  }
  return settled;
}

std::optional<completion> service::try_receive() noexcept {
  auto& s = *state_;
  if (!s.count)
    return {};
  auto value = std::exchange(s.ready[s.first], std::nullopt);
  s.first = (s.first + 1) % s.ready.size();
  --s.count;
  return value;
}

void service::close() noexcept {
  auto& s = *state_;
  s.closing = true;
  if (s.active)
    cancel(s.active->id);
  if (s.waiting)
    cancel(s.waiting->id);
  while (try_receive()) {
  }
}

bool service::drained() const noexcept {
  return state_->closing && !state_->active && !state_->waiting && !state_->count;
}
std::size_t service::held() const noexcept { return state_->budget.used(); }
} // namespace caors::background
