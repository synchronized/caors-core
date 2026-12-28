// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../base/utf8.h"
#include "../detail/validate_codec_schema.h"
#include "caors/serialization/error.h"
#include "plan_set_data.h"

namespace caors::serialization::detail {
namespace {
using kind = caors::value_kind;

error too_large() { return std::make_error_code(std::errc::value_too_large); }

error check_text(std::string_view text, const execution_options& options) {
  if (text.size() > options.max_string_bytes)
    return too_large();
  if (!caors::detail::is_valid_utf8(text))
    return errc::invalid_argument;
  return {};
}

struct frame {
  frame(kind category, std::size_t declared, caors::memory_resource* r)
      : type(category), count(declared), fields(r), elements(r), members(r), entries(r) {}
  kind type;
  std::size_t count;
  std::size_t written = 0;
  caors::guid id{};
  caors::sequence_mode mode{};
  caors::value_tag tag{};
  std::optional<caors::string> name;
  std::optional<caors::value> key;
  caors::value content;
  caors::vector<caors::record_field> fields;
  caors::vector<caors::sequence_element> elements;
  caors::vector<caors::value> members;
  caors::vector<caors::map_entry> entries;

  bool expects_value() const noexcept {
    if (written >= count)
      return false;
    switch (type) {
    case kind::record:
      return name.has_value();
    case kind::sequence:
      return mode == caors::sequence_mode::positional || bool(id);
    case kind::map:
      return key.has_value();
    default:
      return true;
    }
  }
  void append(caors::value v) {
    switch (type) {
    case kind::record:
      fields.push_back({std::move(*name), std::move(v)});
      name.reset();
      break;
    case kind::sequence:
      if (mode == caors::sequence_mode::positional)
        members.push_back(std::move(v));
      else
        elements.push_back({std::exchange(id, {}), std::move(v)});
      break;
    case kind::set:
      members.push_back(std::move(v));
      break;
    case kind::map:
      entries.push_back({std::move(*key), std::move(v)});
      key.reset();
      break;
    default:
      content = std::move(v);
      break;
    }
    ++written;
  }
  result<caors::value> finish() {
    switch (type) {
    case kind::record:
      return caors::value::record(id, fields);
    case kind::sequence:
      return mode == caors::sequence_mode::positional ? caors::value::sequence(members)
                                                      : caors::value::sequence(mode, elements);
    case kind::set:
      return caors::value::set(members);
    case kind::map:
      return caors::value::map(entries);
    default:
      return caors::value::tagged(tag, std::move(content));
    }
  }
};

// 父计划已经计入根节点。每个子事件先检查限额，再复制数据，首个错误一直保留到 finish。
class value_output final : public writer {
public:
  value_output(execution_options& budget, std::size_t depth)
      : budget_(budget), depth_(depth), stack_(budget.scratch_resource) {}
  void start_root_session() {
    if (!budget_.max_depth || budget_.max_depth > 256)
      fail(budget_.max_depth ? errc::invalid_argument : errc::recursion_limit);
    else if (!budget_.max_nodes)
      fail(too_large());
    else
      --budget_.max_nodes;
  }
  result<caors::value, plan_error> finish(error status, bool nullable) {
    if (std::exchange(finished_, true))
      return unexpected{plan_error{errc::invalid_argument}};
    if (error_.failed())
      return unexpected{plan_error{error_}};
    if (status.failed())
      return unexpected{plan_error{status}};
    if (!root_ || !stack_.empty() || (!nullable && root_->kind() == kind::null))
      return unexpected{plan_error{errc::invalid_argument}};
    return std::move(*root_);
  }
  result<void, plan_error> write_child(const plan_set_data& plans, std::size_t child_index,
                                       std::string_view name, const void* source) {
    if (auto cause = field(name); cause.failed())
      return unexpected{plan_error{cause}};
    if (!start())
      return unexpected{plan_error{error_}};
    auto value = capture_codec_child(plans, child_index, source, depth_ + stack_.size(), budget_);
    if (!value)
      return unexpected{std::move(value).error()};
    append(std::move(*value));
    return {};
  }
  error write_null() override { return atom(caors::value{}); }
  error write_bool(bool v) override { return atom(caors::value{v}); }
  error write_i64(std::int64_t v) override { return atom(caors::value{v}); }
  error write_u64(std::uint64_t v) override { return atom(caors::value{v}); }
  error write_f32(float v) override { return atom(caors::value{v}); }
  error write_f64(double v) override { return atom(caors::value{v}); }
  error write_guid(caors::guid v) override { return atom(caors::value{v}); }
  error write_string(std::string_view s) override {
    if (!start())
      return error_;
    if (s.size() > budget_.max_string_bytes)
      return fail(too_large());
    auto text = caors::value::text(s);
    if (!text)
      return fail(errc::invalid_argument);
    append(std::move(*text));
    return {};
  }
  error write_binary(std::span<const std::byte> b) override {
    if (!start())
      return error_;
    if (b.size() > budget_.max_binary_bytes)
      return fail(too_large());
    append(caors::value{caors::shared_byte_buffer::copy(b)});
    return {};
  }
  error begin_record(caors::guid id, std::size_t n) override {
    if (begin(kind::record, n))
      stack_.back().id = id;
    return error_;
  }
  error field(std::string_view name) override {
    if (!at(kind::record) || stack_.back().name)
      return fail(errc::invalid_argument);
    if (auto e = check_text(name, budget_); e.failed())
      return fail(e);
    stack_.back().name.emplace(name);
    return {};
  }
  error end_record() override { return end(kind::record); }
  error begin_sequence(caors::sequence_mode mode, std::size_t n) override {
    if (mode != caors::sequence_mode::positional && mode != caors::sequence_mode::identified)
      return fail(errc::invalid_argument);
    if (begin(kind::sequence, n))
      stack_.back().mode = mode;
    return error_;
  }
  error element_identity(caors::guid id) override {
    if (!at(kind::sequence) || stack_.back().mode != caors::sequence_mode::identified || !id ||
        stack_.back().id)
      return fail(errc::invalid_argument);
    stack_.back().id = id;
    return {};
  }
  error end_sequence() override { return end(kind::sequence); }
  error begin_set(std::size_t n) override {
    begin(kind::set, n);
    return error_;
  }
  error end_set() override { return end(kind::set); }
  error begin_map(std::size_t n) override {
    begin(kind::map, n);
    return error_;
  }
  error key(const caors::value& k) override {
    if (!at(kind::map) || stack_.back().key || !k.is_map_key())
      return fail(errc::invalid_argument);
    if (!child())
      return error_;
    if (auto* text = k.as_string()) {
      if (auto e = check_text(*text, budget_); e.failed())
        return fail(e);
    }
    stack_.back().key = k;
    return {};
  }
  error end_map() override { return end(kind::map); }
  error begin_tagged(caors::value_tag tag) override {
    if (begin(kind::tagged, 1))
      stack_.back().tag = tag;
    return error_;
  }
  error end_tagged() override { return end(kind::tagged); }

private:
  error fail(error e) {
    if (error_.ok())
      error_ = e;
    return error_;
  }
  bool at(kind k) const {
    return !finished_ && error_.ok() && !stack_.empty() && stack_.back().type == k &&
           stack_.back().written < stack_.back().count;
  }
  bool child() {
    if (stack_.size() > budget_.max_depth - depth_) {
      fail(errc::recursion_limit);
      return false;
    }
    if (!budget_.max_nodes) {
      fail(too_large());
      return false;
    }
    --budget_.max_nodes;
    return true;
  }
  bool start() {
    if (finished_) {
      fail(errc::invalid_argument);
      return false;
    }
    if (error_.failed())
      return false;
    if (root_ || (!stack_.empty() && !stack_.back().expects_value())) {
      fail(errc::invalid_argument);
      return false;
    }
    return stack_.empty() || child();
  }
  void append(caors::value value) {
    if (stack_.empty())
      root_ = std::move(value);
    else
      stack_.back().append(std::move(value));
  }
  error atom(caors::value value) {
    if (start())
      append(std::move(value));
    return error_;
  }
  bool begin(kind type, std::size_t n) {
    if (!start())
      return false;
    if ((type != kind::tagged && n > budget_.max_container_items) ||
        n > budget_.max_nodes / (type == kind::map ? 2 : 1)) {
      fail(too_large());
      return false;
    }
    stack_.emplace_back(type, n, budget_.scratch_resource);
    return true;
  }
  error end(kind k) {
    if (finished_ || error_.failed() || stack_.empty() || stack_.back().type != k ||
        stack_.back().written != stack_.back().count)
      return fail(errc::invalid_argument);
    auto v = stack_.back().finish();
    if (!v)
      return fail(v.error());
    stack_.pop_back();
    append(std::move(*v));
    return {};
  }
  execution_options& budget_;
  std::size_t depth_;
  caors::vector<frame> stack_;
  std::optional<caors::value> root_;
  error error_{};
  bool finished_ = false;
};
class field_output final : public codec_write_context {
public:
  field_output(value_output& output, const plan_set_data& plans, const plan_node& node)
      : output_(output), plans_(plans), node_(node) {}
  std::optional<plan_error> issue;

private:
  error write_dynamic_field(std::string_view name, meta::const_any_ref source) override {
    if (issue)
      return issue->cause;
    const auto type = source.get_type();
    if (!source || !plans_.registry.owns(type) || !plans_.registry.resolve(type.id()) ||
        !type.stable_id()) {
      issue = plan_error{errc::invalid_type};
      issue->path.emplace_back(name);
      return issue->cause;
    }
    return write(name, type.id(), source.data());
  }
  error write(std::string_view name, type_id id, const void* source) override {
    if (issue)
      return issue->cause;
    auto child = codec_child(plans_, node_, id);
    if (child) {
      auto written = output_.write_child(plans_, *child, name, source);
      if (written)
        return {};
      issue = std::move(written).error();
    } else {
      issue = plan_error{errc::unsupported};
    }
    issue->path.emplace(issue->path.begin(), name);
    return issue->cause;
  }
  value_output& output_;
  const plan_set_data& plans_;
  const plan_node& node_;
};
} // namespace

result<caors::value, plan_error> capture_codec(const plan_set_data& plans, std::size_t index,
                                               const meta::const_any_ref& source, std::size_t depth,
                                               execution_options& options) {
  const auto& codec = plans.nodes[index].codec;
  auto limits = format_limits(options);
  // 根已在调用方计入节点预算。
  ++limits.max_nodes;
  value_output out{options, depth};
  auto view = codec.bind(source);
  if (!view)
    return unexpected{plan_error{view.error()}};
  field_output context{out, plans, plans.nodes[index]};
  auto status = view->write(out, &context);
  if (context.issue)
    return unexpected{std::move(*context.issue)};
  auto value = out.finish(status, codec.nullable());
  if (value && codec.schema()) {
    auto checked = validate_codec_schema(*codec.schema(), *value, limits);
    if (!checked)
      return unexpected{std::move(checked).error()};
  }
  return value;
}

// 输入已经由 Core 验证结构唯一性。这里只检查执行预算，不调用原生 Codec。
result<void, plan_error> check_codec_input(reader_node value, const execution_options& opts,
                                           std::size_t depth, std::size_t& remaining) {
  if (depth > opts.max_depth)
    return unexpected{plan_error{errc::recursion_limit}};
  if (!remaining)
    return unexpected{plan_error{too_large()}};
  --remaining;
  if (auto s = value.string()) {
    if (auto e = check_text(*s, opts); e.failed())
      return unexpected{plan_error{e}};
  } else if (auto* b = value.get_if<caors::shared_byte_buffer>()) {
    if (b->view().size() > opts.max_binary_bytes)
      return unexpected{plan_error{too_large()}};
  } else if (const auto count = value.size()) {
    if (*count > opts.max_container_items)
      return unexpected{plan_error{too_large()}};
    for (std::size_t i = 0; i < *count; ++i) {
      const auto name = value.field_name(i);
      if (name) {
        if (auto cause = check_text(*name, opts); cause.failed())
          return unexpected{plan_error{cause}};
      }
      if (auto key = value.key_at(i)) {
        auto checked = check_codec_input(*key, opts, depth + 1, remaining);
        if (!checked)
          return at_entry(std::move(checked).error(), i, true);
      }
      auto checked = check_codec_input(*value.at(i), opts, depth + 1, remaining);
      if (!checked) {
        auto issue = std::move(checked).error();
        if (name) {
          issue.path.emplace(issue.path.begin(), *name);
          return unexpected{std::move(issue)};
        }
        return value.kind() == caors::value_kind::map ? at_entry(std::move(issue), i, false)
                                                      : at_index(std::move(issue), i);
      }
    }
  } else if (auto child = value.content()) {
    return check_codec_input(*child, opts, depth + 1, remaining);
  }
  return {};
}
} // namespace caors::serialization::detail

namespace caors::serialization {
struct value_writer::implementation {
  explicit implementation(execution_options options) : budget(options), output(budget, 1) {
    output.start_root_session();
  }
  execution_options budget;
  serialization::detail::value_output output;
};
value_writer::value_writer(execution_options options)
    : data_(std::make_unique<implementation>(options)) {}
value_writer::~value_writer() = default;
writer& value_writer::events() noexcept { return data_->output; }
result<caors::value, plan_error> value_writer::finish() { return data_->output.finish({}, true); }
} // namespace caors::serialization
