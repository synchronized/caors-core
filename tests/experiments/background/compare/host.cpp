// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "async.h"
#include "web.h"
#include <caors/execution/manual_executor.h>

namespace {
caors::async_runtime runtime;
caors::manual_executor home{4, 4};
std::optional<probe::async_service<probe::web>> bridge;
probe::bytes input;
std::optional<caors::join_handle<probe::answer>> job;
std::optional<probe::response> reply;

caors::task<probe::answer> decode(unsigned size) {
  co_return co_await bridge->submit(std::move(input), {size, 48u << 20});
}
}
extern "C" {
EMSCRIPTEN_KEEPALIVE void open_bridge() { bridge.emplace(); }
EMSCRIPTEN_KEEPALIVE unsigned char* prepare(unsigned size) {
  if (!size || size > probe::max_input || job || reply)
    return nullptr;
  input.resize(size);
  return input.data();
}
EMSCRIPTEN_KEEPALIVE int start_decode(unsigned size) {
  if (!bridge->ready() || job || reply || input.empty())
    return 0;
  auto h = runtime.root_scope().spawn(decode(size), caors::executor_ref{home});
  if (!h)
    return 0;
  job.emplace(std::move(*h));
  home.poll();
  bridge->poll();
  return 1;
}
EMSCRIPTEN_KEEPALIVE const unsigned char* finish_decode(unsigned expected) {
  bridge->poll();
  home.poll();
  if (!job->ready())
    return nullptr;
  auto result = std::move(*job).try_get();
  job.reset();
  if (!result || !std::holds_alternative<probe::response>(*result))
    return nullptr;
  reply.emplace(std::get<probe::response>(std::move(*result)));
  return reply->view().size() == expected ? reply->view().data() : nullptr;
}
EMSCRIPTEN_KEEPALIVE int release_reply() {
  reply.reset();
  return bridge->drained() && !bridge->held() && runtime.drained();
}
EMSCRIPTEN_KEEPALIVE void close_bridge() { bridge.reset(); }
}
