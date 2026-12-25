// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"
#include "caors/platform/detection.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#if CAORS_PLATFORM_WEB
#include <emscripten/emscripten.h>
#endif

namespace example {
using payload = std::unique_ptr<int>;
using answer = caors::result<caors::async_outcome<payload>, caors::submit_error>;
struct device {
  std::optional<caors::completion_source<payload>> pending;
  payload data;
};
struct request {
  device& backend;
  payload data;
  explicit request(device& target) : backend(target), data(std::make_unique<int>(42)) {}
};

caors::task<answer> caors_as_task(caors::scope& owner, request input) {
  auto pair = caors::make_unique_completion<payload>(owner);
  if (!pair)
    co_return caors::unexpected{pair.error()};
  input.backend.data = std::move(input.data);
  input.backend.pending.emplace(std::move(pair->first));
  co_return co_await std::move(pair->second).observe();
}

caors::task<bool> run(device& backend) {
  auto result = co_await request{backend};
  co_return result && *result && **result && ***result == 42;
}

struct session {
  caors::async_runtime runtime;
  caors::manual_executor home{1, 1};
  device backend;
  caors::join_handle<bool> job =
      runtime.root_scope().spawn(run(backend), caors::executor_ref{home}).value();
};

void resume(void* context) {
  std::unique_ptr<session> s{static_cast<session*>(context)};
  if (s->home.poll() != 1 || !s->job.ready() || !std::move(s->job).get() || !s->runtime.drained())
    std::abort();
  std::puts("async request resumed");
}

void finish(void* context) {
  auto& s = *static_cast<session*>(context);
  if (!s.backend.pending || !s.backend.pending->try_set_value(std::move(s.backend.data)) ||
      s.job.ready())
    std::abort();
#if CAORS_PLATFORM_WEB
  emscripten_async_call(resume, context, 0);
#else
  resume(context);
#endif
}
} // namespace example

int main() {
  auto s = std::make_unique<example::session>();
  if (s->home.poll() != 1 || s->job.ready())
    return 1;
#if CAORS_PLATFORM_WEB
  emscripten_async_call(example::finish, s.release(), 0);
#else
  example::finish(s.release());
#endif
}
