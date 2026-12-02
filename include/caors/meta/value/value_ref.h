// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_VALUE_REF_H_
#define CAORS_META_VALUE_VALUE_REF_H_

#include "caors/core/erased_storage.h"
#include "caors/meta/cap/associative/contract.h"
#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include "caors/meta/cap/variant/contract.h"
#include "caors/meta/property_binding.h"

namespace caors::meta {

class key_step;

/** @brief 当前位置的能力。查询不得执行属性 getter 或使借用失效。 */
struct location_access {
  bool available = false;
  bool readable = false;
  bool const_borrow = false;
  bool mutable_borrow = false;
  bool copy_write = false;
  bool move_write = false;
};

namespace detail {
struct value_path_access;
struct location_ops {
  location_access (*access)(const void*);
  const_any_ref (*borrow_const)(const void*);
  any_ref (*borrow_mutable)(const void*);
  bool (*aliases_owner)(const void*, const any&);
  result<any> (*read)(const void*, memory_resource*);
  result<void> (*write_copy)(const void*, const any_ref&);
  result<void> (*write_move)(const void*, any&);
};
} // namespace detail

/** @brief 拥有定位参数，借用宿主和注册代。移动位置句柄会转移访问权。 */
template <bool Mutable> class basic_value_ref final {
public:
  basic_value_ref() = default;
  /** @brief 创建直接位置。源引用的只读性始终生效。 */
  [[nodiscard]] static CAORS_API basic_value_ref direct(any_ref object);
  /** @brief 定位本地实例属性。宿主类型或注册代不匹配时返回空位置。 */
  [[nodiscard]] static CAORS_API basic_value_ref property(property_binding binding, any_ref host);

  [[nodiscard]] static basic_value_ref direct(const_any_ref object)
    requires(!Mutable)
  {
    return direct(detail::any_ref_access::read_only(object));
  }
  [[nodiscard]] static basic_value_ref property(property_binding binding, const_any_ref host)
    requires(!Mutable)
  {
    return property(std::move(binding), detail::any_ref_access::read_only(host));
  }

  /** @brief 按下标定位序列。每次操作重新查找，越界时暂不可用，原宿主须继续存活。 */
  [[nodiscard]] static CAORS_API basic_value_ref sequence_element(any_ref host, std::size_t index);

  /** @brief 按 GUID 定位身份序列元素。重排后随身份移动，删除后暂不可用。 */
  [[nodiscard]] static CAORS_API basic_value_ref identified_element(any_ref host, base::guid id);

  /** @brief 按预期原生类型定位独占对象；所有者清空或换成其他类型时位置暂不可用。 */
  [[nodiscard]] static CAORS_API basic_value_ref owned_element(any_ref host, type_id actual);

  /** @brief 拥有自定义定位模型。模型在每次操作时定位对象，宿主和资源须活过句柄。
   * 只读模型提供 access、borrow_const、read。可写模型另提供 borrow_mutable、write_copy 和
   * write_move。 若候选可能拥有宿主，模型须提供 aliases_owner(any) 检查。写入模型只修改对象，
   * 句柄负责在成功后消费候选。
   */
  template <typename Model>
  [[nodiscard]] static basic_value_ref
  locate(type native, Model model, memory_resource& resource = base::default_resource()) {
    static constexpr auto ops = [] {
      detail::location_ops table{};
      table.access = [](const void* p) { return static_cast<const Model*>(p)->access(); };
      table.borrow_const = [](const void* p) -> const_any_ref {
        return static_cast<const Model*>(p)->borrow_const();
      };
      table.read = [](const void* p, memory_resource* r) {
        return static_cast<const Model*>(p)->read(r);
      };
      if constexpr (Mutable) {
        table.borrow_mutable = [](const void* p) {
          return static_cast<const Model*>(p)->borrow_mutable();
        };
        table.aliases_owner = [](const void* p, const any& owner) {
          if constexpr (requires(const Model& m) { m.aliases_owner(owner); })
            return static_cast<const Model*>(p)->aliases_owner(owner);
          else
            return false;
        };
        table.write_copy = [](const void* p, const any_ref& v) {
          return static_cast<const Model*>(p)->write_copy(v);
        };
        table.write_move = [](const void* p, any& v) {
          return static_cast<const Model*>(p)->write_move(v);
        };
      }
      return table;
    }();
    basic_value_ref ref;
    if (native) {
      ref.storage_ = core::erased_storage(resource);
      ref.storage_.template emplace<Model>(std::move(model));
      ref.type_ = std::move(native);
      ref.ops_ = &ops;
    }
    return ref;
  }

  [[nodiscard]] bool valid() const noexcept { return storage_.data() != nullptr; }
  [[nodiscard]] type get_type() const noexcept { return valid() ? type_ : type{}; }
  [[nodiscard]] bool available() const { return access().available; }
  [[nodiscard]] bool readable() const {
    auto a = access();
    return a.available && a.readable;
  }
  [[nodiscard]] bool const_borrowable() const {
    auto a = access();
    return a.available && a.const_borrow;
  }
  [[nodiscard]] bool borrowable() const {
    auto a = access();
    return Mutable && a.available && a.mutable_borrow;
  }
  [[nodiscard]] bool writable() const {
    auto a = access();
    return Mutable && a.available && (a.copy_write || a.move_write);
  }

  /** @brief 返回真实对象的只读借用。宿主销毁或位置变化后借用失效。 */
  [[nodiscard]] const_any_ref try_borrow_const() const {
    if (!const_borrowable())
      return {};
    auto ref = ops_->borrow_const(storage_.data());
    return type_.same_context_type(ref.get_type()) ? ref : const_any_ref{};
  }
  [[nodiscard]] any_ref try_borrow() const
    requires Mutable
  {
    if (!borrowable())
      return {};
    auto ref = ops_->borrow_mutable(storage_.data());
    return ref.mutable_data() && type_.same_context_type(ref.get_type()) ? ref : any_ref{};
  }
  /** @brief 返回拥有的值。原生 getter 的异常原样传播。 */
  [[nodiscard]] result<any> read(memory_resource* resource = nullptr) const {
    if (!readable())
      return unexpected{error{registration_errc::invalid_field}};
    auto value = ops_->read(storage_.data(), resource);
    if (value && !type_.same_context_type(value->get_type()))
      return unexpected{error{registration_errc::invalid_type}};
    return value;
  }
  /** @brief 复制同代同类型的源对象。 */
  [[nodiscard]] result<void> set(const_any_ref source) const
    requires Mutable
  {
    auto a = access();
    if (!a.available || !a.copy_write || !type_.same_context_type(source.get_type()))
      return unexpected{error{registration_errc::invalid_field}};
    return ops_->write_copy(storage_.data(), detail::any_ref_access::read_only(source));
  }
  /** @brief 优先移动写入，成功后清空候选。进入原生操作后失败可改变候选值。 */
  [[nodiscard]] result<void> set(any&& source) const
    requires Mutable
  {
    auto written = install(source);
    if (written)
      source.reset();
    return written;
  }

  /** @brief 同步编辑真实可写借用；仅缺少该能力时转用候选。回调返回 result<void>。 */
  template <typename Edit>
  [[nodiscard]] result<void> modify(Edit&& edit, memory_resource* resource = nullptr) const
    requires Mutable
  {
    if (!borrowable())
      return modify_copy(std::forward<Edit>(edit), resource);
    auto target = try_borrow();
    if (!target)
      return unexpected{error{registration_errc::invalid_field}};
    return std::forward<Edit>(edit)(target);
  }
  /** @brief 读取独立候选，回调成功才安装。回调不得保存借用。 */
  template <typename Edit>
  [[nodiscard]] result<void> modify_copy(Edit&& edit, memory_resource* resource = nullptr) const
    requires Mutable
  {
    if (!writable())
      return unexpected{error{registration_errc::invalid_field}};
    auto candidate = read(resource);
    if (!candidate)
      return unexpected{candidate.error()};
    auto target = candidate->ref();
    result<void> edited = std::forward<Edit>(edit)(target);
    if (!edited)
      return edited;
    return set(std::move(*candidate));
  }
  /** @brief 转移定位模型并永久降级为只读访问。 */
  [[nodiscard]] basic_value_ref<false> as_const() &&
    requires Mutable
  {
    basic_value_ref<false> ref;
    ref.type_ = std::move(type_);
    ref.storage_ = std::move(storage_);
    ref.ops_ = ops_;
    return ref;
  }

private:
  friend struct detail::value_path_access;
  result<void> install(any& source) const
    requires Mutable
  {
    auto a = access();
    if (!a.available || !(a.move_write || a.copy_write) ||
        !type_.same_context_type(source.get_type()))
      return unexpected{error{registration_errc::invalid_field}};
    // 候选若拥有目标本身，消费候选会销毁宿主；复制回退同样需要此检查。
    if (ops_->aliases_owner(storage_.data(), source))
      return unexpected{error{registration_errc::invalid_field}};
    return a.move_write ? ops_->write_move(storage_.data(), source)
                        : ops_->write_copy(storage_.data(), std::as_const(source).ref());
  }

  template <bool> friend class basic_value_ref;
  template <cap::access> friend class cap::variant_view;
  static CAORS_API basic_value_ref bound_variant(
      any_ref host, const cap::capability_binding<cap::variant>* binding, std::size_t index);
  template <cap::access> friend class cap::optional_view;
  static CAORS_API basic_value_ref
  bound_optional(any_ref host, const cap::capability_binding<cap::optional>* binding);
  template <cap::access> friend class cap::associative_view;
  static CAORS_API basic_value_ref bound_mapped(any_ref host,
                                                const cap::capability_binding<cap::associative>* binding,
                                                const key_step& key);
  template <cap::access> friend class cap::sequence_view;
  template <cap::access> friend class cap::sequence_identity_view;
  static CAORS_API basic_value_ref
  bound_element(any_ref host, const cap::capability_binding<cap::sequence>* sequence,
                const cap::capability_binding<cap::sequence_identity>* identity, std::size_t index,
                base::guid id);
  location_access access() const {
    return valid() ? ops_->access(storage_.data()) : location_access{};
  }
  type type_{};
  core::erased_storage storage_{};
  const detail::location_ops* ops_ = nullptr;
};

/** @brief 可写及只读位置句柄，const 限定句柄本身不改变其访问权限。 */
using value_ref = basic_value_ref<true>;
using const_value_ref = basic_value_ref<false>;

/** @brief 从源标量精确转换整数或浮点数，构造目标类型候选，再通过位置的正式写入路径安装。
 * 两端使用各自注册代的绑定。布尔、文本、越界和有损转换返回失败。
 * 转换不读取目标旧值；候选构造或转换失败时不会调用 setter。
 */
[[nodiscard]] CAORS_API result<void> scalar_convert(const value_ref& target, const any_ref& source,
                                                    memory_resource* resource = nullptr);

} // namespace caors::meta

#endif
