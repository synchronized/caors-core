// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#if defined(_WIN32)
#define P03_EXPORT __declspec(dllexport)
#else
#define P03_EXPORT __attribute__((visibility("default")))
#endif
