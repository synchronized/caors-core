// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/codec.h"
#include "caors/serialization/error.h"
#include "caors/serialization/types.h"

#include "caors/meta/detail/call_guard.h"

namespace caors::serialization {

codec_capability::codec_capability(meta::type owner) noexcept : owner_(std::move(owner)) {
  const meta::detail::layer_call_guard guard{owner_};
  if (guard && owner_)
    ops_ = owner_.get_raw_ops<codec_ops>();
}

bool codec_capability::valid() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && owner_ && ops_ && ops_->valid();
}

bool codec_view::matches_host() const noexcept {
  return ops_ && owner_ && source_ && source_.get_type().id() == owner_.id();
}

bool codec_view::valid() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && matches_host() && ops_->valid();
}

type_id codec_capability::type() const noexcept {
  return valid() ? owner_.id() : type_id::invalid();
}

bool codec_capability::can_write() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && owner_ && ops_ && ops_->can_write();
}

bool codec_capability::can_read() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && owner_ && ops_ && ops_->can_read();
}

bool codec_capability::can_make_value() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && owner_ && ops_ && ops_->can_make_value();
}

decode_requirement codec_capability::requirement() const noexcept {
  const meta::detail::layer_call_guard guard{owner_};
  return guard && owner_ && ops_ ? ops_->requirement : decode_requirement::none;
}

error codec_view::write(const serialization::context& context, field_writer& writer) const {
  const meta::detail::layer_call_guard codec_guard{owner_};
  const meta::detail::layer_call_guard host_guard{source_.get_type()};
  if (!codec_guard || !host_guard || !matches_host()) {
    return {errc::unsupported};
  }

  if (ops_->write_ref != nullptr) {
    return ops_->write_ref(context, writer, source_);
  }

  if (ops_->write != nullptr) {
    any copied = source_.to_any();
    if (!copied.valid()) {
      return {errc::unsupported};
    }

    return ops_->write(context, writer, copied);
  }

  return {errc::unsupported};
}

error codec_view::read(const serialization::context& context, field_reader& reader) const {
  const meta::detail::layer_call_guard codec_guard{owner_};
  const meta::detail::layer_call_guard host_guard{source_.get_type()};
  if (!codec_guard || !host_guard || !matches_host()) {
    return {errc::unsupported};
  }
  if (!source_.writable() || !ops_->can_read()) {
    return {errc::unsupported};
  }
  if (!context.satisfies(ops_->requirement)) {
    return {errc::unsupported};
  }

  return ops_->read(context, reader, source_);
}

result<core::value> codec_view::make_value(const serialization::context& context) const {
  const meta::detail::layer_call_guard codec_guard{owner_};
  const meta::detail::layer_call_guard host_guard{source_.get_type()};
  if (!codec_guard || !host_guard || !matches_host()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  if (ops_->make_value_ref != nullptr) {
    return ops_->make_value_ref(context, source_);
  }

  if (ops_->make_value != nullptr) {
    any copied = source_.to_any();
    if (!copied.valid()) {
      return caors::unexpected{caors::error{errc::unsupported}};
    }

    return ops_->make_value(context, copied);
  }

  return caors::unexpected{caors::error{errc::unsupported}};
}

codec_capability find_codec(meta::type type) { return codec_capability{type}; }

} // namespace caors::serialization
