// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/counter.h"
#include "caors/diagnostics/log_buffer.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Diagnostics 组件向调用方传播了 GLM 设置"
#endif

namespace {
struct receiver final : caors::diagnostics::log_sink {
  bool ok = false;
  void write(const caors::diagnostics::log_record& record) override {
    ok = record.text == "ready" && record.category == "game";
  }
};
} // namespace

int main() {
  using namespace caors::diagnostics;
  counter frames;
  frames.add();
  const auto frame = frames.snapshot();
  if (frame.value != 1 || frame.overflowed)
    return 1;
  logger log;
  log_buffer buffer{2, 32};
  receiver sink;
  log.set_sink(&buffer);
  log.write(log_level::info, "game", [] { return "ready"; });
  return buffer.drain(sink) == 1 && sink.ok ? 0 : 1;
}
