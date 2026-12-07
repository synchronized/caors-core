// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/shared_library.h"

#include "caors/platform/config.h"

#include <string>
#include <utility>

#if CAORS_HAS_DYNAMIC_LIBRARIES
#if CAORS_PLATFORM_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#endif

namespace caors::platform {
namespace {

class library_error_category final : public std::error_category {
public:
  const char* name() const noexcept override { return "caors.platform.library"; }

  std::string message(int value) const override {
    switch (static_cast<library_errc>(value)) {
    case library_errc::success:
      return "success";
    case library_errc::invalid_path:
      return "invalid library path";
    case library_errc::not_found:
      return "library file not found";
    case library_errc::load_failed:
      return "library load failed";
    case library_errc::close_failed:
      return "library close failed";
    case library_errc::unsupported:
      return "dynamic loading is unsupported";
    }
    return "unknown library error";
  }
};

} // namespace

std::error_code make_error_code(library_errc code) noexcept {
  static const library_error_category category;
  return {static_cast<int>(code), category};
}

shared_library::shared_library(shared_library&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)), path_(std::move(other.path_)) {
  other.path_.clear();
}

shared_library& shared_library::operator=(shared_library&& other) noexcept {
  if (this == &other) {
    return *this;
  }

  if (!close()) {
    return *this;
  }
  handle_ = std::exchange(other.handle_, nullptr);
  path_ = std::move(other.path_);
  other.path_.clear();
  return *this;
}

shared_library::~shared_library() { static_cast<void>(close()); }

result<shared_library, library_errc> shared_library::open(const std::filesystem::path& path,
                                                          library_load_mode mode) {
  if (path.empty() || path.native().find(std::filesystem::path::value_type{}) !=
                          std::filesystem::path::string_type::npos) {
    return unexpected{library_errc::invalid_path};
  }

#if CAORS_HAS_DYNAMIC_LIBRARIES
  // 路径复制可能抛出；在取得原生句柄前完成复制，之后只移动所有权。
  auto owned_path = path;
#if CAORS_PLATFORM_WINDOWS
  static_cast<void>(mode);
  HMODULE native = LoadLibraryExW(owned_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  void* handle = reinterpret_cast<void*>(native);
#else
  const int flags = RTLD_NOW | (mode == library_load_mode::global ? RTLD_GLOBAL : RTLD_LOCAL);
  void* handle = dlopen(owned_path.c_str(), flags);
#endif

  if (handle == nullptr) {
    std::error_code status;
    const bool exists = std::filesystem::exists(owned_path, status);
    return unexpected{!exists && !status ? library_errc::not_found : library_errc::load_failed};
  }

  return shared_library{handle, std::move(owned_path)};
#else
  static_cast<void>(mode);
  return unexpected{library_errc::unsupported};
#endif
}

void* shared_library::find_symbol(std::string_view name) const {
#if CAORS_HAS_DYNAMIC_LIBRARIES
  if (!loaded() || name.empty() || name.find('\0') != std::string_view::npos) {
    return nullptr;
  }

  const std::string terminated{name};
#if CAORS_PLATFORM_WINDOWS
  const FARPROC symbol = GetProcAddress(reinterpret_cast<HMODULE>(handle_), terminated.c_str());
  return reinterpret_cast<void*>(symbol);
#else
  return dlsym(handle_, terminated.c_str());
#endif
#else
  static_cast<void>(name);
  return nullptr;
#endif
}

result<void, library_errc> shared_library::close() noexcept {
#if CAORS_HAS_DYNAMIC_LIBRARIES
  if (!loaded()) {
    path_.clear();
    return {};
  }

#if CAORS_PLATFORM_WINDOWS
  const bool succeeded = FreeLibrary(reinterpret_cast<HMODULE>(handle_)) != 0;
#else
  const bool succeeded = dlclose(handle_) == 0;
#endif
  if (!succeeded) {
    return unexpected{library_errc::close_failed};
  }

  handle_ = nullptr;
  path_.clear();
#endif
  return {};
}

} // namespace caors::platform
