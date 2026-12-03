// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include "caors/serialization/plan_io.h"

#include <ctrack.hpp>

#include <array>
#include <cstdlib>
#include <iostream>

namespace caors::benchmarks {

void benchmark_serialization(std::size_t iterations) {
  benchmark_actor actor{7, 95.5F, true, "Ada"};
  const std::array writer_fields{
      serialization::field_schema{serialization::make_field("id")},
      serialization::field_schema{serialization::make_field("health")},
      serialization::field_schema{serialization::make_field("active")},
      serialization::field_schema{serialization::make_field("name")},
  };
  const auto& fixture = frozen_actor_plan();
  const auto& plan = fixture.plan;
  const auto actor_type = fixture.type;
  const auto instance = meta::make_any_ref(actor_type, actor);
  const auto schema = plan.export_schema().value();
  const auto& fields = std::get<serialization::schema_record>(schema.nodes()[schema.root()]).fields;
  const std::array<caors::meta::property, 4> actor_properties{
      actor_type.find_property("id"),
      actor_type.find_property("health"),
      actor_type.find_property("active"),
      actor_type.find_property("name"),
  };
  for (const caors::meta::property& property : actor_properties) {
    if (!property) {
      std::cerr << "benchmark 序列化属性未注册\n";
      std::exit(EXIT_FAILURE);
    }
  }

  const auto encoded = serialization::to_messagepack(plan, instance.as_const()).value();
  const auto parsed_json = serialization::decode_value_json(schema, benchmark_actor_json).value();
  const auto parsed_messagepack =
      serialization::decode_value_messagepack(schema, encoded.view()).value();
  const auto expected = make_benchmark_actor_record(actor);
  if (parsed_json != expected || parsed_messagepack != expected ||
      plan.capture(instance).value() != expected) {
    std::cerr << "两种格式与原生采集的基准输入不一致" << '\n';

    std::exit(EXIT_FAILURE);
  }

  {
    CTRACK_NAME("serialization.plan_capture");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto result = plan.capture(instance);
      if (result.failed()) {
        std::cerr << "序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume_value(result.value());
    }
  }

  {
    CTRACK_NAME("serialization.plan_find");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto found = fixture.plans.find(actor_type);
      consume(static_cast<std::uintptr_t>(static_cast<bool>(found)));
    }
  }

  {
    CTRACK_NAME("serialization.plan_schema_property_lookup");
    for (std::size_t index = 0; index < iterations; ++index) {
      for (const auto& field : fields) {
        const auto property = actor_type.find_property(std::string_view{field.name});
        consume(static_cast<std::uintptr_t>(static_cast<bool>(property)));
      }
    }
  }

  {
    CTRACK_NAME("serialization.properties_get_ref");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::any_ref id = actor_properties[0].get_ref(instance);
      const caors::any_ref health = actor_properties[1].get_ref(instance);
      const caors::any_ref active = actor_properties[2].get_ref(instance);
      const caors::any_ref name = actor_properties[3].get_ref(instance);
      consume_address(id.try_get<int>());
      consume_address(health.try_get<float>());
      consume_address(active.try_get<bool>());
      consume_address(name.try_get<caors::string>());
    }
  }

  {
    CTRACK_NAME("serialization.field_refs_to_core_value");
    for (std::size_t index = 0; index < iterations; ++index) {
      const core::value id{*actor_properties[0].get_ref(instance).try_get<int>()};
      const core::value health{*actor_properties[1].get_ref(instance).try_get<float>()};
      const core::value active{*actor_properties[2].get_ref(instance).try_get<bool>()};
      const core::value name{
          std::string_view{*actor_properties[3].get_ref(instance).try_get<caors::string>()}};
      consume_value(id);
      consume_value(health);
      consume_value(active);
      consume_value(name);
    }
  }

  {
    CTRACK_NAME("serialization.manual_core_record");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto record = make_benchmark_actor_record(actor);
      consume_value(record);
    }
  }

  {
    CTRACK_NAME("serialization.schema_encode_json");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto json = serialization::encode_value_json(schema, expected).value();
      consume(json.size());
    }
  }

  {
    CTRACK_NAME("serialization.direct_json_writer_object");
    caors::string output;
    output.reserve(benchmark_actor_json.size());
    caors::serialization::json_writer writer{output};
    for (std::size_t index = 0; index < iterations; ++index) {
      output.clear();
      writer.reset();
      const caors::error status = write_benchmark_actor_json_direct(writer, actor, writer_fields);
      if (status.failed()) {
        std::cerr << "直接 JSON writer benchmark 失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(output.size()));
    }
  }

  {
    CTRACK_NAME("serialization.plan_write_json_reused_buffer");
    caors::string output;
    output.reserve(benchmark_actor_json.size());
    serialization::json_writer writer{output};
    for (std::size_t index = 0; index < iterations; ++index) {
      writer.reset();
      const auto status = plan.write(writer, instance.as_const());
      if (status.failed()) {
        std::cerr << "JSON 复用 buffer 序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(output.size()));
    }
  }

  {
    CTRACK_NAME("serialization.plan_to_json");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto result = serialization::to_json(plan, instance.as_const());
      if (result.failed()) {
        std::cerr << "JSON 序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume_value(result.value());
    }
  }

  {
    CTRACK_NAME("serialization.schema_decode_json");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto result = serialization::decode_value_json(schema, benchmark_actor_json);
      if (result.failed()) {
        std::cerr << "JSON parse benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume_value(result.value());
    }
  }

  {
    CTRACK_NAME("serialization.plan_restore_json_value");
    for (std::size_t index = 0; index < iterations; ++index) {
      benchmark_actor target{};
      const auto status = plan.restore_into(meta::make_any_ref(actor_type, target), parsed_json);
      if (status.failed()) {
        std::cerr << "DOM 反序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }
  }

  {
    CTRACK_NAME("serialization.schema_decode_messagepack");
    for (std::size_t index = 0; index < iterations; ++index) {
      auto result = serialization::decode_value_messagepack(schema, encoded.view());
      if (result.failed()) {
        std::cerr << "MessagePack parse benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume_value(result.value());
    }
  }

  {
    CTRACK_NAME("serialization.plan_restore_messagepack_value");
    for (std::size_t index = 0; index < iterations; ++index) {
      benchmark_actor target{};
      const auto status =
          plan.restore_into(meta::make_any_ref(actor_type, target), parsed_messagepack);
      if (status.failed()) {
        std::cerr << "MessagePack DOM 反序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }
  }

  {
    CTRACK_NAME("serialization.plan_read_messagepack");
    for (std::size_t index = 0; index < iterations; ++index) {
      benchmark_actor target{};
      const auto status = serialization::read_messagepack_from(
          plan, meta::make_any_ref(actor_type, target), encoded.view());
      if (status.failed()) {
        std::cerr << "MessagePack typed benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }
  }

  {
    CTRACK_NAME("serialization.plan_read_json");
    for (std::size_t index = 0; index < iterations; ++index) {
      benchmark_actor target{};
      const auto status = serialization::read_json_from(
          plan, meta::make_any_ref(actor_type, target), benchmark_actor_json);
      if (status.failed()) {
        std::cerr << "JSON 反序列化 benchmark 对象失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }
  }
}

} // namespace caors::benchmarks
