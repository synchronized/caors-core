// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/background/service.h"
#include "caors/base/assert.h"
#include "caors/base/config.h"

#if defined(__EMSCRIPTEN__)
#include "web.h"
#endif

#include <array>
#include <atomic>
#include <cstring>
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
    owned_compute_fn owned_fn{};
    sink deliver;
    std::uint32_t op{};
    memory_budget::reservation work;
    byte_buffer input{};
    output out;
    bool cancelled{};
    std::optional<caors::submit_error> rejected;
    std::optional<compute_error> error;
    std::atomic<bool> returned{};
  };
  std::optional<executor_ref> executor;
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

  impl(std::optional<executor_ref> ex, std::span<const operation> ops, std::size_t bytes)
      : executor(ex), operations(ops.begin(), ops.end()), budget(bytes) {
    if (operations.empty())
      invalid("empty background operation list");
    for (auto& op : operations) {
      const bool valid_entry =
          ex ? ((op.mode == output_mode::preallocated && op.compute && !op.compute_owned) ||
                (op.mode == output_mode::owned && !op.compute && op.compute_owned))
             : (op.mode == output_mode::preallocated && !op.compute && !op.compute_owned);
      if (!op.key.id || !op.key.version || !op.max_input || !op.max_output || !valid_entry)
        invalid("invalid background operation");
      for (auto& previous : operations) {
        if (&previous == &op)
          break;
        if (previous.key.id == op.key.id)
          invalid("duplicate background operation");
      }
    }
  }

  void compute_owned(request& r) noexcept {
    const auto limit = r.out.charge_.size();
    auto bytes = r.owned_fn(std::as_const(r.input).view(), limit);
    if (!bytes) {
      r.error = compute_error{compute_errc::operation_failed, caors::submit_error::invalid,
                              bytes.error()};
      return;
    }
    const auto head = bytes->prefix_size_;
    if (head > limit || bytes->capacity_ > limit - head || bytes->size_ > bytes->capacity_ ||
        (!bytes->data_ && bytes->capacity_)) {
      r.error = compute_error{compute_errc::invalid_output};
      return;
    }
    if (!head) {
      r.out.owned_ = std::move(bytes->data_);
      r.out.size_ = bytes->size_;
      return;
    }
    // 拼接时两块存储短暂共存，释放原块后才能归还额外额度。
    const auto total = head + bytes->size_;
    auto extra = budget.try_reserve(total);
    if (!extra) {
      r.error = compute_error{compute_errc::budget_exhausted};
      return;
    }
    if (!r.out.data_.try_reserve(total)) {
      r.error = compute_error{compute_errc::out_of_memory};
      return;
    }
    r.out.data_.resize_uninitialized(total);
    std::memcpy(r.out.data_.data(), bytes->prefix_.data(), head);
    if (bytes->size_)
      std::memcpy(r.out.data_.data() + head, bytes->data_.get(), bytes->size_);
    bytes->data_.reset();
  }

  void dispatch(request& r) noexcept {
    active = &r;
#if defined(__EMSCRIPTEN__)
    if (!executor) {
      caors_bg_send(this, static_cast<unsigned>(r.id.sequence), r.op, r.input.data(),
                    r.input.size(), r.out.data_.size());
      return;
    }
#endif
    // 执行器可能内联执行。只写回请求，终态统一由宿主发布。
    auto posted = executor->try_post(work_item{[this, &r]() noexcept {
      if (std::this_thread::get_id() == host) {
        r.error = compute_error{compute_errc::wrong_thread};
      } else if (r.owned_fn) {
        compute_owned(r);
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
    if (r.deliver) {
      auto deliver = std::move(r.deliver);
      if (r.error)
        deliver(unexpected{*r.error});
      else
        deliver(std::move(r.out));
    } else if (!closing) {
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
#if defined(__EMSCRIPTEN__)
service::service(web_worker worker, std::span<const operation> ops, std::size_t bytes)
    : state_(std::make_unique<impl>(std::nullopt, ops, bytes)) {
  if (!worker.url || !*worker.url || !worker.manifest || !*worker.manifest || !worker.timeout_ms ||
      worker.timeout_ms > INT32_MAX)
    invalid("invalid background worker");
  caors_bg_open(state_.get(), worker.url, worker.manifest, worker.timeout_ms);
}
#endif

service_status service::status() const noexcept {
  if (state_->closing)
    return drained() ? service_status::drained : service_status::closing;
#if defined(__EMSCRIPTEN__)
  if (!state_->executor) {
    const int status = caors_bg_state(state_.get());
    if (status < 0)
      return service_status::unavailable;
    if (!status)
      return service_status::starting;
  }
#endif
  return service_status::ready;
}

service::~service() {
  close();
  poll();
  if (!drained())
    CAORS_FATAL("background service destroyed with work in flight");
}

result<ticket, submit_error> service::try_submit(operation_id key, byte_buffer& input,
                                                 limits cap) noexcept {
  return accept(key, input, cap, {});
}

result<ticket, submit_error> service::accept(operation_id key, byte_buffer& input, limits cap,
                                             sink deliver) noexcept {
  auto& s = *state_;
  if (std::this_thread::get_id() != s.host)
    return unexpected{submit_error::wrong_thread};
  if (s.closing)
    return unexpected{submit_error::closed};
  const auto current = status();
  if (current == service_status::starting)
    return unexpected{submit_error::not_ready};
  if (current == service_status::unavailable)
    return unexpected{submit_error::unavailable};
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
  if (s.sequence == UINT64_MAX || (!s.executor && s.sequence == UINT32_MAX))
    return unexpected{submit_error::exhausted};
  // 轮询预留完成记录，协程只占请求槽。满载的轮询出口不阻塞协程。
  if (s.waiting || (!deliver && s.count + (s.active && !s.active->deliver) >= s.ready.size()))
    return unexpected{submit_error::full};
  auto working = input.capacity() + cap.scratch;
  if (!s.executor) {
    // Web 把独立传输缓冲区计入工作集，物理 Wasm 堆另行观测。
    const auto remaining = std::numeric_limits<std::size_t>::max() - working;
    if (input.size() > INT32_MAX || cap.output > INT32_MAX || input.size() > remaining ||
        cap.output > remaining - input.size())
      return unexpected{submit_error::invalid_size};
    working += input.size() + cap.output;
  }
  auto work = s.budget.try_reserve(working);
  if (!work)
    return unexpected{submit_error::budget_exhausted};
  auto charge = s.budget.try_reserve(cap.output);
  if (!charge)
    return unexpected{submit_error::budget_exhausted};
  auto& r = s.slots[s.active == &s.slots[0] ? 1 : 0];
  if (!op->compute_owned) {
    if (!r.out.data_.try_reserve(cap.output))
      return unexpected{submit_error::out_of_memory};
    r.out.data_.resize_uninitialized(cap.output);
  }
  r.id = {s.instance, ++s.sequence};
  r.fn = op->compute;
  r.owned_fn = op->compute_owned;
  r.op = key.id;
  r.deliver = std::move(deliver);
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
#if defined(__EMSCRIPTEN__)
  if (!s.executor && s.active) {
    auto& r = *s.active;
    unsigned info[2]{};
    const int status = caors_bg_take(&s, r.cancelled ? nullptr : r.out.data_.data(), info);
    if (status < 0)
      r.error = compute_error{compute_errc::worker_lost};
    else if (status == 1)
      r.out.data_.resize_uninitialized(info[0]);
    else if (status == 2)
      r.error =
          compute_error{compute_errc::operation_failed, caors::submit_error::invalid, info[1]};
    else if (status == 3)
      r.error = compute_error{compute_errc::invalid_output};
    if (status)
      r.returned.store(true, std::memory_order_relaxed);
  }
#endif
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
  if (s.closing)
    return;
  s.closing = true;
#if defined(__EMSCRIPTEN__)
  if (!s.executor)
    caors_bg_stop(&s);
#endif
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
