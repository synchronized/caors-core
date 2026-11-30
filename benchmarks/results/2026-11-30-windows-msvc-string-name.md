<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Windows MSVC 驻留名称查询基线

在 Windows 10 22H2（10.0.19045）、Intel Core i5-8600K、MSVC 19.41.34123.0 x64 上，
比较 v0.8.0 源码基线 `ee680d5e` 和 Foundation 提交 `be6367a7`。两份源码使用相同的
`windows-msvc-release` 动态库 preset 和 Ninja，启用 benchmark 和严格警告，关闭测试和示例。
分别构建 `caors_benchmarks`，运行时把对应构建目录的 `src` 放在 PATH 最前面。

每轮按基线、Foundation 顺序各启动一个新进程执行 `caors_benchmarks.exe 100000`。
共三轮，记录同一份[名称基准源码](../core/string_name_bench.cpp)中两个循环的计时。
hot_lookup 重复用同一字符串构造名称；compare 比较两个已驻留的句柄。两者都包含写结果到
benchmark sink 的开销。

| 用例 | 提交 | 第一轮 | 第二轮 | 第三轮 | 中位数 | 每次迭代 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| hot_lookup | ee680d5e | 12.85 ms | 13.00 ms | 13.42 ms | 13.00 ms | 130.0 ns |
| hot_lookup | be6367a7 | 6.06 ms | 6.02 ms | 5.51 ms | 6.02 ms | 60.2 ns |
| compare | ee680d5e | 142.60 µs | 144.80 µs | 146.60 µs | 144.80 µs | 1.448 ns |
| compare | be6367a7 | 146.30 µs | 149.40 µs | 141.90 µs | 146.30 µs | 1.463 ns |

本机重复驻留同一名称的循环中位耗时下降约 54%。两个提交之间包含查询避免构造临时键、
驻留表复用文本字节以及缓存名称哈希等多项改动；该用例无法分离各改动的贡献。
此处未测冷插入、透明哈希容器查询、并发争用或分配数量，不能由此设定这些操作的预算。
