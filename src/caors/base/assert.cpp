// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/assert.h"

#include <cinttypes>
#include <cstdio>
#include <exception>

namespace caors::base {
namespace {
void report(const char* kind, const char* message, std::source_location where) noexcept {
  std::fprintf(stderr, "%s:%" PRIuLEAST32 ": %s: %s\n", where.file_name(), where.line(), kind,
               message ? message : "");
  std::fflush(stderr);
}
} // namespace

void fatal(const char* message, std::source_location where) noexcept {
  report("CAORS_FATAL", message, where);
  std::terminate();
}

bool detail::verify_failed(const char* expression, std::source_location where) noexcept {
  report("CAORS_VERIFY", expression, where);
  return false;
}

} // namespace caors::base
