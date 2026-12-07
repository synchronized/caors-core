// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "module.h"

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"
#include "caors/serialization/native.h"
#include "caors/serialization/record_migration.h"
#if defined(CAORS_SCENE_DYNAMIC)
#include "caors/platform/shared_library.h"
#endif

#include <array>
#include <cstdio>
#include <exception>

namespace {
using namespace caors;
namespace ser = serialization;

bool failure(const char* message) {
  std::fprintf(stderr, "%s\n", message);
  return false;
}

// 旧存档只认识 points。当前契约从模块登记的原生类型导出。
bool load_edit_save(const ser::plan& plan) {
  const std::array<ser::schema_node, 2> old_nodes{
      ser::schema_record{scene_player_guid, 1, {{"points", 1, false}}}, data::value_kind::int64};
  auto old_schema = ser::data_schema::build(old_nodes);
  auto current = plan.export_schema();
  if (!old_schema || !current)
    return failure("导出新旧存档契约失败");
  const std::array versions{*old_schema, *current};
  const std::array revisions{ser::record_revision{scene_player_guid, 1, 2, {{"points", "score"}}}};
  auto migration = ser::record_migration::build(versions, revisions);
  auto input = ser::json::decode(*old_schema, R"({"points":41})");
  if (!migration || !input)
    return failure("创建迁移规则或解码旧存档失败");
  auto migrated = migration->migrate(*input);
  auto player = meta::any::default_construct(plan.root_type());
  if (!migrated || !plan.restore_into(player.borrow(), *migrated))
    return failure("迁移或安装玩家对象失败");
  const auto score = plan.root_type().find_property("score");
  if (!score || score.try_get<int>(player.borrow()) != 41 || !score.try_set(player.borrow(), 42))
    return failure("反射编辑分数失败");
  auto value = plan.capture(player.borrow());
  if (!value)
    return failure("捕获当前玩家失败");
  auto saved = ser::messagepack::encode(*current, *value);
  if (!saved)
    return failure("写入 MessagePack 失败");
  auto restored = meta::any::default_construct(plan.root_type());
  auto decoded = ser::messagepack::decode(*current, saved->view());
  if (!decoded || !plan.restore_into(restored.borrow(), *decoded) ||
      score.try_get<int>(restored.borrow()) != 42)
    return failure("重读新版存档失败");
  return true;
}

bool run_scene(decltype(&register_scene) setup, bool& unloaded) {
  meta::registry_builder types;
  if (!setup(types, &unloaded))
    return failure("登记玩家类型失败");
  auto registry = types.build();
  if (!registry)
    return failure("构建注册代失败");
  auto player = registry->resolve(scene_player_guid);
  ser::plan_set_builder builder{*registry};
  if (builder.add_root(player, ser::plan_operation::capture | ser::plan_operation::restore_into))
    return failure("登记存档根失败");
  auto plans = builder.build();
  if (!plans)
    return failure("构建存档计划失败");
  auto plan = plans->find(player);
  if (!plan)
    return failure("查找存档计划失败");

  execution::manual_executor jobs_queue{1}, game{1};
  jobs::scheduler scheduler{execution::executor_ref{jobs_queue}};
  async::async_runtime runtime;
  jobs::job_graph_builder graph;
  graph.add([&](jobs::job_context& job) noexcept {
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      if (!load_edit_save(*plan))
        job.fail();
#if CAORS_HAS_EXCEPTIONS
    } catch (const std::exception& error) {
      failure(error.what());
      job.fail();
    }
#endif
  });
  auto built = std::move(graph).build();
  if (!built)
    return failure("构建作业图失败");
  auto run = scheduler.submit(*built);
  if (!run)
    return failure("提交作业图失败");
  auto wait =
      runtime.root_scope().spawn(integration::await_job(*run), execution::executor_ref{game});
  const bool waiting = game.poll() == 1 && wait && !wait->ready();
  game.close();
  jobs_queue.close();
  while (jobs_queue.poll()) {
  }
  while (game.poll()) {
  }
  return waiting && wait->ready() && std::move(*wait).get() == jobs::job_status::succeeded &&
         scheduler.drained() && runtime.drained();
}
} // namespace

int main(int argc, char** argv) {
  bool unloaded = false;
#if defined(CAORS_SCENE_DYNAMIC)
  if (argc != 2)
    return 1;
  auto module = caors::platform::shared_library::open(argv[1]);
  if (!module)
    return 2;
  auto setup = module->find_function<decltype(&register_scene)>("register_scene");
  const bool ok = setup && run_scene(setup, unloaded) && !unloaded;
  return module->close() && unloaded && ok ? 0 : 3;
#else
  (void)argc;
  (void)argv;
  return run_scene(&register_scene, unloaded) ? 0 : 3;
#endif
}
