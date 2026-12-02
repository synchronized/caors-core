// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/tuple.h"
#include "caors/meta/value/view_factory.h"

namespace caors::meta {
tuple_view make_tuple_view(any_ref source) noexcept {
  if (!source || !source.get_type().capability<cap::tuple>())
    return {};
  return tuple_view{std::move(source)};
}

pair_view make_pair_view(any_ref source) noexcept {
  if (source.get_type().kind() != type_kind::pair)
    return {};
  auto positions = make_tuple_view(std::move(source));
  return positions.size() == 2 ? pair_view{std::move(positions)} : pair_view{};
}

bool tuple_view::valid() const noexcept {
  const detail::layer_call_guard guard{host_.get_type()};
  return guard && host_.valid() && host_.get_type().capability<cap::tuple>().valid();
}

std::size_t tuple_view::size() const noexcept {
  return host_.get_type().capability<cap::tuple>().size();
}

std::optional<meta::type> tuple_view::get_element_type(std::size_t index) const noexcept {
  auto type = host_.get_type().capability<cap::tuple>().element_type(index);
  return type ? std::optional{type} : std::nullopt;
}

any_ref tuple_view::element_ref(std::size_t index) const {
  if (host_.writable()) {
    auto view = host_.capability<cap::tuple, cap::access::read_write>();
    return view ? view->at(index) : any_ref{};
  }
  auto view = host_.capability<cap::tuple>();
  return view ? view->at(index) : any_ref{};
}

bool tuple_view::set_element(std::size_t index, const any& value) const {
  const detail::layer_call_guard guard{host_.get_type()};
  return guard && element_ref(index).try_set(value);
}

bool pair_view::valid() const noexcept { return positions_.valid(); }
meta::type pair_view::get_first_type() const noexcept {
  return positions_.get_element_type(0).value_or(meta::type{});
}
meta::type pair_view::get_value_type() const noexcept {
  return positions_.get_element_type(1).value_or(meta::type{});
}
any_ref pair_view::first_ref() const { return positions_.element_ref(0); }
any_ref pair_view::second_ref() const { return positions_.element_ref(1); }
any_ref pair_view::value_ref() const { return second_ref(); }
bool pair_view::set_first(const any& value) const { return positions_.set_element(0, value); }
bool pair_view::set_second(const any& value) const { return positions_.set_element(1, value); }
} // namespace caors::meta
