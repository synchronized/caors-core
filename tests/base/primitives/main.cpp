// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/assert.h"
#include "caors/base/clock.h"
#include "caors/base/config.h"
#include "caors/base/sha256.h"

static_assert(caors::config::has_exceptions == (CAORS_HAS_EXCEPTIONS != 0));
static_assert(caors::config::default_new_alignment >= alignof(std::max_align_t));
static_assert(caors::base::steady_clock::is_steady);

int main() {
  const auto digest = caors::base::sha256({});
  return CAORS_VERIFY(digest && digest->front() == std::byte{0xe3}) ? 0 : 1;
}
