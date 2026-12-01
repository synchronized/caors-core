// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_PLAN_SET_H_
#define CAORS_SERIALIZATION_PLAN_SET_H_

#include "caors/core/value/value.h"
#include "caors/meta/registry_ref.h"
#include "caors/meta/value/any_ref.h"

namespace caors::serialization {

/** @brief 记录默认只采集显式包含的字段，all 表示包含本地实例属性。 */
enum class record_policy { explicit_only, all };
/** @brief inherit 沿用本记录策略；显式字段默认 include。 */
enum class field_policy { inherit, include, exclude };

/** @brief 挂载到属性的稳定数据名与授权策略。空数据名沿用属性名。 */
struct field {
  base::string name{};
  field_policy policy = field_policy::include;
};

/** @brief 挂载到反射类型上的显式记录授权。 */
struct record {
  record_policy policy = record_policy::explicit_only;
};

/** @brief 计划构建或采集失败的位置。路径从根到出错字段，独立拥有名称。 */
struct plan_error {
  error cause;
  base::vector<base::string> path{};
};

namespace detail {
struct plan_set_data;
}

/** @brief 原生采集预算，根深度为 1，max_depth 最高为 256。 */
struct capture_limits {
  std::size_t max_depth = 64;
  std::size_t max_nodes = 1024U * 1024U;
};

/** @brief 强持有所属注册代及不可变的采集计划，可并发用于独立输入。 */
class plan_set_ref final {
public:
  /** @brief 从显式根采集不可变值；源对象须在调用期间有效且可读。 */
  [[nodiscard]] CAORS_API result<core::value, plan_error> capture(const meta::any_ref& root,
                                                                  capture_limits limits = {}) const;

private:
  friend class plan_set_builder;
  explicit plan_set_ref(std::shared_ptr<const detail::plan_set_data> data)
      : data_(std::move(data)) {}
  std::shared_ptr<const detail::plan_set_data> data_;
};

/** @brief 只为显式根和可达属性编译采集计划。失败时不发布部分结果。 */
class plan_set_builder final {
public:
  explicit plan_set_builder(meta::registry_ref registry) : registry_(std::move(registry)) {}
  /** @brief 添加同代类型作为可独立采集的根。重复登记同一类型幂等。 */
  [[nodiscard]] CAORS_API error add_root(meta::type type);
  template <typename T> [[nodiscard]] error add_root() { return add_root(registry_.resolve<T>()); }
  [[nodiscard]] CAORS_API result<plan_set_ref, plan_error> build() const;

private:
  meta::registry_ref registry_;
  base::vector<meta::type> roots_;
};

} // namespace caors::serialization

#endif
