// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/canonical.h"

#include "caors/serialization/error.h"

#include <algorithm>
#include <tuple>

namespace caors::serialization::canonical_v1 {
namespace {
auto tag_key(const schema_case& branch) {
  if (auto* global = std::get_if<global_tag>(&branch.tag))
    return std::tuple{false, global->id, std::uint32_t{}};
  auto local = std::get<scoped_tag>(branch.tag);
  return std::tuple{true, local.domain, local.id};
}

// 从根按规范边顺序广度优先编号。首次发现即登记，递归和共享边都只引用原编号。
result<data_schema> normalize(const data_schema& schema) {
  const auto nodes = schema.nodes();
  vector<std::size_t> ids(nodes.size(), nodes.size());
  vector<std::size_t> queue{schema.root()};
  ids[schema.root()] = 0;
  auto remap = [&](std::size_t& index) {
    auto& id = ids[index];
    if (id == nodes.size()) {
      id = queue.size();
      queue.push_back(index);
    }
    index = id;
  };
  vector<schema_node> ordered;
  for (std::size_t next = 0; next < queue.size(); ++next) {
    auto& node = ordered.emplace_back(nodes[queue[next]]);
    if (auto* r = std::get_if<schema_record>(&node)) {
      // data_schema::build 已按字段名排序。
      for (auto& field : r->fields)
        remap(field.child);
    } else if (auto* sequence = std::get_if<schema_sequence>(&node)) {
      remap(sequence->element);
    } else if (auto* set = std::get_if<schema_set>(&node)) {
      remap(set->element);
    } else if (auto* mapping = std::get_if<schema_map>(&node)) {
      remap(mapping->key);
      remap(mapping->mapped);
    } else if (auto* opt = std::get_if<schema_optional>(&node)) {
      remap(opt->element);
    } else if (auto* enumeration = std::get_if<schema_enum>(&node)) {
      std::ranges::sort(enumeration->names);
    } else if (auto* tagged = std::get_if<schema_tagged>(&node)) {
      std::ranges::sort(tagged->cases, {}, tag_key);
      for (auto& branch : tagged->cases)
        remap(branch.child);
    }
  }
  auto validated = data_schema::build(ordered);
  if (!validated)
    return unexpected{validated.error().cause};
  return *validated;
}
} // namespace

result<caors::sha256_digest> fingerprint(const data_schema& schema) {
  auto graph = normalize(schema);
  if (!graph)
    return unexpected{graph.error()};
  auto document = encode_schema(*graph);
  if (!document)
    return unexpected{document.error()};
  auto bytes = canonical_v1::encode(*document);
  if (!bytes)
    return unexpected{bytes.error()};
  caors::sha256_hasher hash;
  constexpr std::string_view domain = "caors.schema.fingerprint.v1";
  if (auto e = hash.update(std::as_bytes(std::span{domain})); e.failed())
    return unexpected{e};
  if (auto e = hash.update(bytes->view()); e.failed())
    return unexpected{e};
  return hash.digest();
}

error check_fingerprint(const data_schema& schema, const caors::sha256_digest& expected) {
  auto actual = fingerprint(schema);
  if (!actual)
    return actual.error();
  if (*actual != expected)
    return errc::schema_mismatch;
  return {};
}
} // namespace caors::serialization::canonical_v1
