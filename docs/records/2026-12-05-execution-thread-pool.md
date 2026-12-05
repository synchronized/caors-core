<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M06 有界线程池验收

以 `feature/foundation-redesign` 的 `27135b36` 为起点，将手动执行器的普通席位、续体席位和 FIFO 用于固定线程池。[当前接口](../reference/tasks.md#execution-线程池) · [线程池用例](../../tests/execution/thread_pool/thread_pool_test.cpp)

| 环境 | 结果 |
| --- | --- |
| Windows x64 MSVC Debug 共享库 | 公开头、手动执行器、新线程池和旧 Tasks 线程池四组 CTest 全部通过。新线程池的七个用例另连续运行 100 轮。 |
| Windows x64 clang-cl 安装包消费者 | 从全新前缀加载 MSVC 共享库。两个执行器关闭后，后台 worker 通过预留许可投递前台回调，池外 join 与主线程轮询均完成。 |
| Emscripten 单线程 Debug 静态库，Node | `caors.web.protocol` 通过。创建 Execution 线程池报告 `operation_not_supported`，手动执行器可兑现许可并排空。[Web 用例](../../tests/web/platform_test.cpp) |

双 worker 用例占满全部运行线程，再填满普通队列并关闭，仍能兑现预留的续体。另覆盖普通提交已获接纳但捕获对象尚在移动、最后一个回调捕获对象析构期间的状态、外部放弃许可唤醒 worker、重复 join 和拒绝本池自 join。四个生产者向容量为 2 的队列投递 160 个任务，每项只执行一次。

故障注入逐次拒绝池向指定内存资源发起的构造分配。MSVC Debug 的空线程句柄容器曾在构造调试迭代器元数据时终止。改为启动前按线程数一次构造全部句柄槽，所有注入点均抛出分配错误并释放已分配内存。本次未模拟操作系统在第 N 次启动线程时失败；原生 Linux、macOS 与并发 sanitizer 留到版本平台验收。

```powershell
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error -R '^caors\.(execution\.(thread_pool|manual_executor)|tasks\.thread_pool|headers)$'
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error --repeat until-fail:100 -R '^caors\.execution\.thread_pool$'
ctest --test-dir build/p08-execution-web --output-on-failure --no-tests=error -R '^caors\.web\.protocol$'
```
