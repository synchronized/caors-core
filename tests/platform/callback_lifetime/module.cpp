// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/diagnostics/log_route.h"

#include <new>
#include <string>

namespace {

struct module_lifetime {
  lifetime_observation* observed{};
  ~module_lifetime() {
    if (observed != nullptr) {
      observed->destructions_at_unload = observed->destructions;
      ++observed->unloads;
    }
  }
};

module_lifetime lifetime;

struct fixture_category final : std::error_category {
  const char* name() const noexcept override { return "fixture"; }
  std::string message(int value) const override {
    return "module failure " + std::to_string(value);
  }
};

fixture_category category;

struct module_object : object_view {
  explicit module_object(int& count) : object_view{42}, destroyed(count) {}
  module_object(module_object&&) = delete;
  ~module_object() { ++destroyed; }
  int& destroyed;
};

struct payload {
  lifetime_observation& observed;
  ~payload() { ++observed.destructions; }
};

} // namespace

#ifdef _WIN32
#define FIXTURE_EXPORT __declspec(dllexport)
#else
#define FIXTURE_EXPORT __attribute__((visibility("default")))
#endif

#if !defined(CAORS_STATIC_DEFINE)
extern "C" FIXTURE_EXPORT void populate(caors::erased_storage* storage,
                                        caors::owned_object<object_view>* owner, int* count) {
  storage->emplace<module_object>(*count);
  *owner = caors::make_owned_as<object_view, module_object>(*count);
}

#endif

extern "C" FIXTURE_EXPORT const std::error_category* get_category() { return &category; }

extern "C" FIXTURE_EXPORT void make_callback(lifetime_observation* observed, module_callback* out) {
  lifetime.observed = observed;
  *out = {new (std::nothrow) payload{*observed},
          [](void* data) {
            ++static_cast<payload*>(data)->observed.calls;
#if !defined(CAORS_STATIC_DEFINE)
            using namespace caors::diagnostics;
            static constexpr log_emitter events{"module.callback"};
            events.write({log_level::error,
                          "payload",
                          "fixture",
                          {3, 4},
                          caors::error{std::error_code{7, category}}},
                         [] { return "module text"; });
#endif
          },
          [](void* data) { delete static_cast<payload*>(data); }};
}
