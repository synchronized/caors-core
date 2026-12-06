// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/type_id.h"
#include "domain.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <typeinfo>
#include <utility>

namespace {
using namespace p03;
using clock_type = std::chrono::steady_clock;
constexpr std::size_t types = 64, iterations = 4096;
template <std::size_t I> struct sample_type {};
struct context {
  domain queries, declarations, bindings;
  std::array<id, types> provided{};
};
using operation = id (*)(context&);
struct methods {
  operation baseline, candidate, rtti, provided, registration;
};
template <std::size_t I> methods for_type() {
  using t = sample_type<I>;
  return {[](context&) { return caors::type_id_of<t>().value(); },
          [](context& ctx) { return ctx.queries.query<t>(); },
          [](context&) -> id { return typeid(t).hash_code(); },
          [](context& ctx) { return ctx.provided[I]; },
          [](context& ctx) -> id {
            auto key = ctx.declarations.declare_shared<t>();
            return ctx.bindings.bind(key) == binding::added;
          }};
}
template <std::size_t... I> auto make_cases(std::index_sequence<I...>) {
  return std::array{for_type<I>()...};
}
using table = std::array<methods, types>;
template <std::size_t N> void report(const char* name, std::array<double, N>& ns) {
  std::sort(ns.begin(), ns.end());
  std::printf("%s p50/p95/p99=%.2f/%.2f/%.2f ns\n", name, ns[(N * 50 + 99) / 100 - 1],
              ns[(N * 95 + 99) / 100 - 1], ns[(N * 99 + 99) / 100 - 1]);
}
double nanos(clock_type::time_point start) {
  return std::chrono::duration<double, std::nano>(clock_type::now() - start).count();
}
id cold(const char* name, context& ctx, const table& cases, operation methods::* path) {
  std::array<double, types> samples;
  id sum = 0;
  for (std::size_t i = 0; i < types; ++i) {
    const auto start = clock_type::now();
    sum += (cases[i].*path)(ctx);
    samples[i] = nanos(start);
  }
  report(name, samples);
  return sum;
}
id hot(const char* name, context& ctx, const table& cases, operation methods::* path) {
  std::array<double, 101> samples;
  id sum = 0;
  // 第 0 轮预热；每个样本遍历全部 64 种类型，分位数统计每轮平均耗时。
  for (std::size_t r = 0; r <= samples.size(); ++r) {
    auto start = clock_type::now();
    for (std::size_t i = 0; i < iterations; ++i)
      sum += (cases[i % types].*path)(ctx);
    if (r)
      samples[r - 1] = nanos(start) / iterations;
  }
  report(name, samples);
  return sum;
}
}

int main() {
  context ctx;
  auto cases = make_cases(std::make_index_sequence<types>{});
  for (std::size_t i = 0; i < types; ++i)
    ctx.provided[i] = cases[i].candidate(ctx);
  // 显式 token 的取值预先准备，登记实验使用新域。
  context measure;
  measure.provided = ctx.provided;
  id sum = cold("name_first", measure, cases, &methods::baseline);
  sum += cold("domain_first", measure, cases, &methods::candidate);
  if (cold("declare_and_bind", measure, cases, &methods::registration) != types)
    return 1;
  sum += hot("name_hot", measure, cases, &methods::baseline);
  sum += hot("domain_hot", measure, cases, &methods::candidate);
  sum += hot("rtti_hash_hot", measure, cases, &methods::rtti);
  sum += hot("provided_hot", measure, cases, &methods::provided);
  std::printf("checksum=%llu\n", static_cast<unsigned long long>(sum));
}
