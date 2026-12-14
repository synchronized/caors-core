// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/scheduler.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors::jobs;
using namespace caors;
TEST_CASE("跨域依赖在绑定入口兑现，Required 拒绝外部推进", "[jobs.domains]") {
  manual_executor host{1, 3};
  auto second = host.create_lane({1, 2, 1, 1});
  REQUIRE(second);
  job_graph_builder builder;
  auto first_domain = builder.add_domain(job_affinity::required);
  auto second_domain = builder.add_domain(job_affinity::required);
  int value{};
  auto first = builder.add([&](job_context&) noexcept { value = 5; }, first_domain);
  auto next = builder.add([&](job_context&) noexcept { value *= 3; }, second_domain);
  REQUIRE(first);
  REQUIRE(next);
  REQUIRE(builder.precede(*first, *next));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  std::array bindings{job_domain_binding{first_domain, executor_ref{host}},
                      job_domain_binding{second_domain, executor_ref{**second}}};
  scheduler s{manual_drive};
  CHECK(s.submit(*graph).error() == job_error::invalid);
  auto duplicate = bindings;
  duplicate[1].domain = first_domain;
  CHECK(s.submit(*graph, {{}, duplicate}).error() == job_error::invalid);
  for (job_domain_id id : {job_domain_id{}, job_domain_id{3}}) {
    auto invalid = bindings;
    invalid[0].domain = id;
    CHECK(s.submit(*graph, {{}, invalid}).error() == job_error::invalid);
    CHECK(host.poll() == 0);
  }
  CHECK(execute_inline(*graph).error() == job_error::forbidden);
  auto run = s.submit(*graph, {{}, bindings});
  REQUIRE(run);
  CHECK(s.pump(*run, 5).value() == 0);
  CHECK(run->wait().error() == job_error::forbidden);
  CHECK(s.help_until(*run).error() == job_error::forbidden);
  host.close();
  REQUIRE(host.poll_n(1) == 1);
  CHECK(value == 5);
  REQUIRE(host.poll_n(1) == 1);
  CHECK(value == 15);
  CHECK(s.drained());
}
TEST_CASE("多域接纳退回早先的许可，Preferred 允许定向协助", "[jobs.domains]") {
  manual_executor first{0, 1}, full{0, 0};
  job_graph_builder b;
  auto a = b.add_domain(job_affinity::preferred);
  auto c = b.add_domain(job_affinity::required);
  int count{};
  REQUIRE(b.add([&](job_context&) noexcept { ++count; }, a));
  REQUIRE(b.add([&](job_context&) noexcept { ++count; }, c));
  auto graph = std::move(b).build();
  REQUIRE(graph);
  scheduler s{manual_drive};
  std::array bindings{job_domain_binding{a, executor_ref{first}},
                      job_domain_binding{c, executor_ref{full}}};
  CHECK(s.submit(*graph, {{}, bindings}).error() == job_error::full);
  REQUIRE(first.reserve_continuation());
  CHECK(count == 0);
  manual_executor other{0, 1};
  bindings[1].target = executor_ref{other};
  auto run = s.submit(*graph, {{}, bindings});
  REQUIRE(run);
  CHECK(s.pump(*run, 4).value() == 1);
  REQUIRE(other.poll() == 1);
  CHECK(run->ready());
  CHECK_FALSE(s.drained());
  REQUIRE(first.poll() == 1);
  CHECK(count == 2);
  CHECK(s.drained());
}
TEST_CASE("子图默认继承父域，显式映射只使用已绑定执行器", "[jobs.domains]") {
  manual_executor a{0, 3}, b{0, 2};
  int sequence{};
  job_graph_builder cb;
  auto local = cb.add_domain(job_affinity::required);
  auto x = cb.add([&](job_context&) noexcept { sequence = sequence * 10 + 2; });
  auto y = cb.add([&](job_context&) noexcept { sequence = sequence * 10 + 3; }, local);
  REQUIRE(y);
  REQUIRE(cb.precede(x, *y));
  auto child = std::move(cb).build();
  REQUIRE(child);
  job_graph_builder pb;
  auto pa = pb.add_domain(job_affinity::required),
       pb_domain = pb.add_domain(job_affinity::required);
  std::array mappings{job_domain_mapping{local, pb_domain}};
  bool accepted{}, invalid{}, forbidden{};
  REQUIRE(pb.add(
      [&](job_context& ctx) noexcept {
        sequence = 1;
        auto bad = ctx.spawn_joined(*child, std::array{job_domain_mapping{local, {3}}});
        invalid = !bad && bad.error() == job_error::invalid;
        auto down = ctx.spawn_joined(*child, std::array{job_domain_mapping{local, {}}});
        forbidden = !down && down.error() == job_error::forbidden;
        accepted = ctx.spawn_joined(*child, mappings).has_value();
      },
      pa));
  auto parent = std::move(pb).build();
  REQUIRE(parent);
  std::array bindings{job_domain_binding{pa, executor_ref{a}},
                      job_domain_binding{pb_domain, executor_ref{b}}};
  scheduler s{manual_drive};
  auto run = s.submit(*parent, {{2, 2, 1}, bindings});
  REQUIRE(run);
  REQUIRE(a.poll_n(1) == 1);
  CHECK(invalid);
  CHECK(forbidden);
  REQUIRE(accepted);
  CHECK(s.pump(4) == 0);
  CHECK(a.poll_n(1) == 1);
  CHECK(sequence == 12);
  CHECK(b.poll_n(1) == 1);
  CHECK(sequence == 123);
  CHECK(run->status() == job_status::succeeded);
}

TEST_CASE("共享执行器的多域图在关闭与取消后只通知一次并排空", "[jobs.domains]") {
  for (int backend = 0; backend < 3; ++backend) {
    manual_executor host{0, 6};
    scheduler manual{manual_drive}, automatic{executor_ref{host}, 1};
    auto persistent = scheduler::with_drivers(driver_executor_ref{host}, {1, 1, 1});
    REQUIRE(persistent);
    auto& owner = backend == 0 ? manual : backend == 1 ? automatic : **persistent;
    job_graph_builder builder;
    auto a = builder.add_domain(job_affinity::required);
    auto b = builder.add_domain(job_affinity::required);
    int calls = 0, notifications = 0;
    auto first = builder.add([&](job_context&) noexcept { ++calls; }, a);
    auto second = builder.add([&](job_context&) noexcept { ++calls; }, b);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(builder.precede(*first, *second));
    auto graph = std::move(builder).build().value();
    std::array bindings{job_domain_binding{a, executor_ref{host}},
                        job_domain_binding{b, executor_ref{host}}};
    auto run = owner.submit(graph, {{}, bindings});
    REQUIRE(run);
    run->on_complete(unique_function<void(job_status) noexcept>{[&](job_status status) noexcept {
      notifications += status == job_status::cancelled ? 1 : 10;
    }});
    owner.close();
    (*persistent)->close();
    host.close();
    REQUIRE(host.poll_n(1) == 1);
    CHECK(calls == 1);
    run->request_cancel();
    for (int i = 0; i < 8; ++i)
      host.poll();
    CHECK(calls == 1);
    CHECK(run->status() == job_status::cancelled);
    CHECK(notifications == 1);
    CHECK(owner.drained());
    CHECK(host.state() == executor_state::stopped);
  }
}

TEST_CASE("外部协助 Preferred 节点不占用 Lane 的工作项额度", "[jobs.domains]") {
  manual_executor host{0, 0};
  auto lane = host.create_lane({1, 1, 1, 1});
  REQUIRE(lane);
  scheduler s{manual_drive};
  job_graph_builder b;
  auto preferred = b.add_domain(job_affinity::preferred);
  int count{};
  REQUIRE(b.add([&](job_context&) noexcept { ++count; }, preferred));
  auto graph = std::move(b).build().value();
  std::array bindings{job_domain_binding{preferred, executor_ref{**lane}}};
  bool advanced{};
  REQUIRE((*lane)->try_post(work_item{[&]() noexcept {
    auto run = s.submit(graph, {{}, bindings});
    if (run) {
      auto step = s.pump(*run, 1);
      advanced = step && *step == 1 && run->ready();
    }
  }}));
  REQUIRE(host.poll_n(1) == 1);
  CHECK(advanced);
  CHECK(count == 1);
  CHECK_FALSE(s.drained());
  CHECK(host.poll_n(1) == 1);
  CHECK(count == 1);
  CHECK(s.drained());
}

} // namespace
