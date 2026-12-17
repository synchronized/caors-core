// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

// 仅在实现文件中使用。区间限同一线程的词法块，不得跨挂起点。
// 名称和消息使用字符串字面量，开关关闭时参数不求值。
#if defined(CAORS_PROFILE_TRACY)
#ifndef TRACY_ENABLE
#error "CAORS profiling requires an enabled Tracy Client"
#endif
#include <tracy/Tracy.hpp>

/** @brief 记录当前函数的同步执行区间。 */
#define CAORS_PROFILE_FUNCTION() ZoneScoped
/** @brief 每个词法块最多声明一个区间。 */
#define CAORS_PROFILE_SCOPE(name) ZoneScopedN(name)
#if defined(CAORS_PROFILE_DETAILED)
#define CAORS_PROFILE_DETAIL_SCOPE(name) ZoneScopedN(name)
#endif
/** @brief 由宿主在真实帧边界调用一次。 */
#define CAORS_PROFILE_FRAME_MARK() FrameMark
/** @brief 发布已有数值快照。每个名称固定单位。 */
#define CAORS_PROFILE_PLOT(name, value) TracyPlot(name, static_cast<double>(value))
/** @brief 在线程入口设置名称。 */
#define CAORS_PROFILE_THREAD(name) ::tracy::SetThreadName(name)
/** @brief 记录低频静态文本。 */
#define CAORS_PROFILE_MESSAGE(text) TracyMessageL(text)
#else
#define CAORS_PROFILE_FUNCTION() ((void)0)
#define CAORS_PROFILE_SCOPE(name) ((void)0)
#define CAORS_PROFILE_FRAME_MARK() ((void)0)
#define CAORS_PROFILE_PLOT(name, value) ((void)0)
#define CAORS_PROFILE_THREAD(name) ((void)0)
#define CAORS_PROFILE_MESSAGE(text) ((void)0)
#endif

#ifndef CAORS_PROFILE_DETAIL_SCOPE
/** @brief 仅在详细采集时记录细粒度同步调用。 */
#define CAORS_PROFILE_DETAIL_SCOPE(name) ((void)0)
#endif
