<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 冻结属性的借用成本

测量代码对应 `d5ba9725`。Windows 10 专业版 19045 x64，Intel Core i5-8600K，MSVC 19.41，
`windows-msvc-release` 共享库，开启 `CAORS_BUILD_BENCHMARKS`。先用 1,000 次迭代试跑，
再连续启动五个进程，每次运行 `caors_benchmarks.exe 100000`。

四条路径使用同一冻结注册代、同一宿主和同一个整数成员。每次取得可写借用、写入循环下标、
读回整数并消费结果。字段查询和 accessor 编译均在计时前完成；复用位置的样本也在计时前绑定宿主。
下表由各轮总耗时换算为纳秒/次。[属性基准源码](../meta/property_bench.cpp)

| 取得借用的方式 | 第一轮 | 第二轮 | 第三轮 | 第四轮 | 第五轮 | 中位数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `accessor.get_ref(&actor)` | 21.6 | 21.1 | 19.6 | 21.7 | 20.6 | 21.1 |
| `field.get_ref(host)` | 60.9 | 67.3 | 55.4 | 61.5 | 55.3 | 60.9 |
| `field.bind(host).try_borrow()` | 177.7 | 203.8 | 158.1 | 173.9 | 160.7 | 173.9 |
| 预先绑定后调用 `position.try_borrow()` | 33.6 | 32.0 | 31.0 | 34.6 | 30.7 | 32.0 |

在此样本中，已编译 accessor 与复用绑定位置的中位数相差 10.9 ns/次。
保留这一入口供调用方已持有声明类地址的热点使用。常规属性绑定和序列化 Plan 仍使用
`property.bind(host)`。本次测量范围限于单个可写成员；整份记录的序列化耗时需单独测量。
