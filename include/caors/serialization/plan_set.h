// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_PLAN_SET_H_
#define CAORS_SERIALIZATION_PLAN_SET_H_

#include "caors/core/value/value.h"
#include "caors/meta/registry_ref.h"
#include "caors/meta/value/value_ref.h"
#include "caors/serialization/cap/codec.h"
#include "caors/serialization/data_schema.h"

namespace caors::meta::cap {
struct associative;
struct sequence;
struct set;
struct optional;
struct variant;
struct enumeration;
struct scalar;
struct owned_object;
struct identity_reference;
struct representation;
}

namespace caors::serialization {

class writer;
class reader;

/** @brief 挂载到原生类型，指定整个计划使用的持久化协议。仅可选择有独立编码策略的协议。 */
template <typename C> struct use_capability;
template <> struct use_capability<cap::codec> {
  static constexpr std::string_view name = "codec";
};
template <> struct use_capability<meta::cap::associative> {
  static constexpr std::string_view name = "associative";
};
template <> struct use_capability<meta::cap::sequence> {
  static constexpr std::string_view name = "sequence";
};
template <> struct use_capability<meta::cap::set> {
  static constexpr std::string_view name = "set";
};
template <> struct use_capability<meta::cap::optional> {
  static constexpr std::string_view name = "optional";
};
template <> struct use_capability<meta::cap::variant> {
  static constexpr std::string_view name = "variant";
};
template <> struct use_capability<meta::cap::enumeration> {
  static constexpr std::string_view name = "enumeration";
};
template <> struct use_capability<meta::cap::scalar> {
  static constexpr std::string_view name = "scalar";
};
template <> struct use_capability<meta::cap::owned_object> {
  static constexpr std::string_view name = "owned_object";
};
template <> struct use_capability<meta::cap::identity_reference> {
  static constexpr std::string_view name = "identity_reference";
};
template <> struct use_capability<meta::cap::representation> {
  static constexpr std::string_view name = "representation";
};

/** @brief 记录默认只采集显式包含的字段，all 表示包含本地实例属性。 */
enum class record_policy { explicit_only, all };
/** @brief inherit 沿用本记录策略；显式字段默认 include。 */
enum class field_policy { inherit, include, exclude };

/** @brief 挂载到属性的稳定数据名与授权策略。空数据名沿用属性名。 */
struct field {
  base::string name{};
  field_policy policy = field_policy::include;
  bool required = false;
};

/** @brief 挂载到反射类型上的显式记录授权。 */
struct record {
  record_policy policy = record_policy::explicit_only;
  /** @brief 此 GUID 的局部存档版本。0 表示未版本化，导出迁移契约时须指定正版本。 */
  std::uint32_t version = 0;
};

/** @brief Variant 的持久化授权。非 nil 域内的稳定 ID 按原生分支下标排列，允许零值。 */
struct variant_schema {
  base::guid domain;
  base::vector<std::uint32_t> alternative_ids;
};

/** @brief 显式构造参数对应的直接字段逻辑名，按原生参数顺序排列。 */
struct constructor_binding {
  base::vector<base::string> fields;
  constructor_binding(std::initializer_list<base::string> names) : fields(names) {}
};

/** @brief 显式工厂的参数字段，以其签名顺序列出。 */
struct factory_binding {
  base::vector<base::string> fields;
  factory_binding(std::initializer_list<base::string> names) : fields(names) {}
};

/** @brief 计划构建或采集失败的位置。路径从根到出错位置，字段名或十进制元素下标均由错误拥有。 */
struct plan_error {
  error cause;
  base::vector<base::string> path{};
  /** @brief 策略冲突或指定协议不可用时，列出相关策略名。 */
  base::vector<base::string> candidates{};
};

namespace detail {
struct plan_set_data;
struct format_plan;
}

/** @brief 根需要的操作，可在注册时组合。 */
enum class plan_operation : unsigned { capture = 1, construct = 2, restore_into = 4, replace = 8 };
constexpr plan_operation operator|(plan_operation a, plan_operation b) noexcept {
  return static_cast<plan_operation>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

/** @brief 原生执行选项。根深度为 1；指定的资源须活过依赖它的临时对象或结果。 */
struct execution_options {
  std::size_t max_depth = 64;
  std::size_t max_nodes = 1024U * 1024U;
  std::size_t max_container_items = 1024U * 1024U;
  std::size_t max_string_bytes = 64U * 1024U * 1024U;
  bool ignore_unknown_fields = false;
  bool allow_intern = false;
  memory_resource* scratch_resource = nullptr;
  memory_resource* result_resource = nullptr;
  /** @brief 单个逻辑二进制值的最大字节数。 */
  std::size_t max_binary_bytes = 64U * 1024U * 1024U;
  /** @brief 单份普通配置输入或输出的最大字节数。 */
  std::size_t max_bytes = 64U * 1024U * 1024U;
};

namespace logical {
/** @brief 接受一个根的逻辑事件，严格验证顺序、数量和预算。finish 成功后结果独立拥有数据。 */
class CAORS_API value_writer final {
public:
  explicit value_writer(execution_options options = {});
  ~value_writer();
  [[nodiscard]] writer& events() noexcept;
  [[nodiscard]] result<core::value, plan_error> finish();

private:
  struct implementation;
  std::unique_ptr<implementation> data_;
};
} // namespace logical

/** @brief 借用计划集中的显式根；执行期间须持有创建它的计划集。 */
class plan final {
public:
  /** @brief 返回编译根在本注册代中的原生类型，可用于借用宿主。 */
  [[nodiscard]] CAORS_API meta::type root_type() const noexcept;
  /** @brief 冻结当前根所选的全部逻辑策略。返回的契约与注册代、原生操作和计划寿命独立。 */
  [[nodiscard]] CAORS_API result<data_schema, schema_error> export_schema() const;
  /** @brief 导出此根可达的版本化记录，根位于首项。结果独立拥有字段名，可在计划集销毁后用于迁移。
   * 无法完整描述的字段返回 unsupported，未版本化的记录返回 invalid_argument。 */
  [[nodiscard]] CAORS_API result<base::vector<record_schema>, plan_error>
  export_record_schemas() const;
  /** @brief 从同代同类型的原生根采集不可变值。 */
  [[nodiscard]] CAORS_API result<core::value, plan_error>
  capture(const meta::any_ref& root, execution_options options = {}) const;
  /** @brief 将当前根按完整逻辑协议写入调用方提供的事件接收器。失败时接收器可能已收到部分事件。 */
  [[nodiscard]] CAORS_API result<void, plan_error>
  write(logical::writer& output, meta::const_any_ref root, execution_options options = {}) const;
  /** @brief 按编译后的字段名将普通配置写到格式后端，输出失败时丢弃本次输出。 */
  [[nodiscard]] CAORS_API result<void, plan_error> write(writer& output, meta::const_any_ref root,
                                                         execution_options options = {}) const;
  /** @brief 从具名字段格式读入并预检，再按原地恢复语义写入同代宿主。 */
  [[nodiscard]] CAORS_API result<void, plan_error>
  restore_into(const meta::any_ref& target, reader& input, execution_options options = {}) const;
  /** @brief 值构造并恢复新对象。Any 拥有对象，反射查询仍借用注册代。 */
  [[nodiscard]] CAORS_API result<meta::any, plan_error>
  construct(const core::value& input, execution_options options = {}) const;
  /** @brief 构造完整候选并写入同代位置。候选失败保留目标，安装遵循目标的原生保证。 */
  [[nodiscard]] CAORS_API result<void, plan_error> replace(const meta::value_ref& target,
                                                           const core::value& input,
                                                           execution_options options = {}) const;
  /** @brief 就地恢复，结构或数值预检失败保留原对象。原生 setter 失败可能留下先前写入。 */
  [[nodiscard]] CAORS_API result<void, plan_error>
  restore_into(const meta::any_ref& target, const core::value& input,
               execution_options options = {}) const;
  /** @brief 从借用节点构造对象，借用只在调用期间有效。 */
  [[nodiscard]] result<meta::any, plan_error> construct(logical::reader_node input,
                                                        execution_options options = {}) const {
    return construct(input.value(), options);
  }
  /** @brief 从借用节点原地恢复目标。 */
  [[nodiscard]] result<void, plan_error> restore_into(const meta::any_ref& target,
                                                      logical::reader_node input,
                                                      execution_options options = {}) const {
    return restore_into(target, input.value(), options);
  }
  /** @brief 从借用节点构造完整候选并安装。 */
  [[nodiscard]] result<void, plan_error> replace(const meta::value_ref& target,
                                                 logical::reader_node input,
                                                 execution_options options = {}) const {
    return replace(target, input.value(), options);
  }

private:
  friend class plan_set_ref;
  friend struct detail::format_plan;
  error prepare_capture(const meta::any_ref& root, execution_options& limits) const;
  plan(const detail::plan_set_data* data, std::size_t index, plan_operation operations)
      : data_(data), index_(index), operations_(operations) {}
  bool permits(plan_operation operation) const noexcept {
    return (static_cast<unsigned>(operations_) & static_cast<unsigned>(operation)) != 0;
  }
  const detail::plan_set_data* data_;
  std::size_t index_;
  plan_operation operations_;
};

/** @brief 共享持有注册代和不可变计划。可并发查询及执行。 */
class plan_set_ref final {
public:
  /** @brief 查询同代的显式根，子计划不能隐式提升为根。 */
  [[nodiscard]] CAORS_API result<plan, plan_error> find(meta::type type) const;

private:
  friend class plan_set_builder;
  explicit plan_set_ref(std::shared_ptr<const detail::plan_set_data> data)
      : data_(std::move(data)) {}
  std::shared_ptr<const detail::plan_set_data> data_;
};

/** @brief 为显式根和可达属性编译请求的操作。失败时不发布部分结果。 */
class plan_set_builder final {
public:
  explicit plan_set_builder(meta::registry_ref registry) : registry_(std::move(registry)) {}
  /** @brief 添加同代类型作为可独立采集的根。重复登记会合并操作要求。 */
  [[nodiscard]] CAORS_API error add_root(meta::type type,
                                         plan_operation operations = plan_operation::capture);
  template <typename T>
  [[nodiscard]] error add_root(plan_operation operations = plan_operation::capture) {
    return add_root(registry_.resolve<T>(), operations);
  }
  [[nodiscard]] CAORS_API result<plan_set_ref, plan_error> build() const;

private:
  meta::registry_ref registry_;
  base::vector<std::pair<meta::type, plan_operation>> roots_;
};

} // namespace caors::serialization

#endif
