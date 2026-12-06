<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P01 宿主替换全局分配函数的重入对照

实验针对 v0.9.0 源码基线 `7868390b`。默认堆的原始分配与标签登记的容器都使用 `std::pmr::new_delete_resource()`。宿主在可执行文件中替换全局分配函数时，这两条路径是否会调用宿主，影响宿主能否在替换函数中委托给 CAORS。原型见[实验提交](https://github.com/synchronized/caors-core/commit/9ea11a0b)。

## 方法与结果

每种情况单独启动进程，先直接调用一次全局分配和释放，确认宿主替换确实生效，再清零计数。对照组使用独立的对齐分配后端。两个委托组分别从一次普通堆申请、首次注册一个长标签开始，宿主替换函数收到请求后调用 `caors::base::allocate`。探针在同一线程第二次进入替换函数时抛出 `std::bad_alloc` 并记录深度。该保护只在实验中启用。

| Release 环境 | 独立宿主后端 | 委托给 CAORS |
| --- | --- | --- |
| Windows x64，MSVC 19.41，静态安装包配动态 CRT（/MD） | CAORS 申请成功，宿主钩子计数 0 | 两条路径均未经过宿主钩子。这组配置没有覆盖递归路径。 |
| Windows x64，MSVC 19.41，将基线内存实现与静态 CRT（/MT）编入同一可执行文件 | 调用 1 次，深度 1，释放成功 | 普通申请、首次标签登记均再次进入宿主钩子，深度 2，由探针中止。关闭委托后重新登记标签获得 ID 1。 |
| Ubuntu 24.04 x64，GCC 14.2、Clang 18.1，基线内存实现编入宿主 | 两种编译器均为深度 1 | 两条委托路径在两种编译器下均到达深度 2。关闭委托后登记成功。见 [Linux 运行记录](https://github.com/synchronized/caors-core/actions/runs/47610481968)。 |

这表明同一套源码在不同链接配置下遇到的分配路径可以不同。若要把“宿主替换函数可委托 CAORS”列入支持范围，应为普通堆的原始块和内部元数据同时提供独立后端，并验证对齐、配对释放、OOM、并发首次使用和关闭期寿命。只调整标签表无法打断普通申请的回调环。

## 复现与边界

在原型提交的工作树运行以下命令。Linux 使用 Ninja 和 Release。Windows 复现 /MT 时使用 VS 2022 x64 generator 并加 `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`。/MD 安装消费对照使用静态包和对应 GLM 安装前缀，设 `P01_ISOLATED_BACKEND=OFF`、`P01_EXPECT_INTERCEPT=OFF`。

```sh
cmake -S tests/prototypes/greenfield-p01 -B build/p01 -G Ninja -DCMAKE_BUILD_TYPE=Release -DP01_ISOLATED_BACKEND=ON -DP01_EXPECT_INTERCEPT=ON
cmake --build build/p01 --config Release
ctest --test-dir build/p01 -C Release -V
```

## 宿主显式委托的候选后端

版本决定支持宿主显式委托，全局替换函数仍由宿主提供。[原型提交 eb504b3c](https://github.com/synchronized/caors-core/commit/eb504b3c) 将堆载荷与标签表元数据放到同一个进程寿命的私有原始内存后端。Windows 使用成对的 `_aligned_malloc/_aligned_free`，Linux 使用 `posix_memalign/free`。宿主探针从静态初始化到退出析构一直启用委托，同线程的递归调用会立即使实验失败。

| 验证 | 结果 |
| --- | --- |
| 普通与过对齐申请 | 零字节、1 字节和 97 字节分别使用 16、64、4096 字节对齐。9 次申请和释放配对，存活字节回到基线。 |
| OOM 与标签发布 | 原始块分配失败返回到宿主，统计保持原值，下一次申请成功。长标签首次登记按实际分配次数逐点注入失败。Windows 为 4 个点，Linux 为 3 个点。每次失败后另一个名称先取得 ID 1，原名称重试得到 ID 2，登记与分配均可继续。 |
| 宿主失败策略 | 未安装恢复函数时，故障注入下的过对齐 nothrow 请求得到空指针。安装 `new_handler` 后，首次原始分配失败，处理函数完成一次临时分配和释放，原请求重试成功。 |
| 并发与退出 | 8 个线程同时首次登记同名标签，取得同一编号，互相释放分配块。计数为 8 次申请、8 次释放。静态构造期间申请的块在退出析构中归还，退出期间首次登记新标签也成功。 |
| 独立编译的插件 | 宿主和插件显式链接同一 Runtime。仅宿主提供替换时，Windows 插件的一次普通 `new` 在宿主钩子和 Runtime 的计数都是 0；Linux 本轮两种工具链均为 1。插件显式调用 CAORS 时两端平台都记录 1 次。插件也编入委托实现时，四组都记录 1 次普通分配及对应释放。Linux 上具体解析到哪个模块的替换函数取决于链接环境。 |

MSVC 19.41 的 /MD、/MT Release 各通过 10 项测试；[Linux GCC 14.2、Clang 18.1 的最终运行](https://github.com/synchronized/caors-core/actions/runs/47612442732)各通过 10 项测试。数字包括旧后端对照。Windows 的 /MD 对照使用静态安装包，/MT 对照直接编译基线内存实现；候选后端分别在对应 CRT 配置重建。共享库实验使用由宿主、插件共同链接的候选后端。

在原型提交按上节命令配置并运行 CTest 即可复现。Windows 也可对隔离源码配置使用 `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL -DP01_EXPECT_INTERCEPT=OFF` 复现 /MD 对照。探针覆盖的是可执行文件启动至退出、插件在同一共享 Runtime 存活期间的分配；动态卸载由 P04 验证。跟踪表与观察器的后续验证见下文。

## 插件私有资源与原位构造

[实验提交 f8510d2b](https://github.com/synchronized/caors-core/commit/f8510d2b) 为普通插件与已委托全局分配的插件各增加一组私有资源测试。插件为池分配器提供自有的固定后备区，耗尽时禁止向外申请。创建入口通过 C++20 `polymorphic_allocator::new_object` 申请存储并原位构造，内部 `pmr::vector` 显式使用同一资源。宿主仅持有句柄，调用插件销毁入口；插件用原分配器的 `delete_object` 析构并归还存储。

- 两组均验证了 64 字节对齐的对象地址和向量的元素地址都位于插件后备区。正常创建和销毁期间，宿主的全局替换计数、CAORS 默认堆的分配与释放计数均保持原值。
- 在向量已分配后令对象构造失败，创建入口返回空句柄。已构造成员和对象原始存储均归还插件资源，完整对象的析构计数未增加。
- Windows MSVC /MD、/MT Release 与 [Linux GCC、Clang](https://github.com/synchronized/caors-core/actions/runs/47617291481) 各通过 12 项测试。本例的插件池由单线程访问；用例覆盖对象寿命内模块保持加载的情形。

## 跟踪表、标签耗尽与观察器

[原型提交 c210e3fb](https://github.com/synchronized/caors-core/commit/c210e3fb) 在已有调试跟踪资源上复用地址表，改用私有原始后端存放状态、节点和桶，另加静止期注册的事件观察器。Windows MSVC /MD、/MT Release 与 [Linux GCC 14、Clang 18](https://github.com/synchronized/caors-core/actions/runs/47620288771) 每组通过 18 项测试。

- Windows 第 9 次、Linux 第 14 次插入触发已有表扩容。对当次两处元数据申请分别注入失败，验证载荷当即归还、元数据占用恢复、旧记录可释放、同规模重试成功。空表构造期间的申请也逐点覆盖。宿主启用全局委托时，256 个业务块在默认堆中均有配对计数，索引元数据额外触发宿主钩子的次数为零。
- 用测试构建把标签上限缩至 3，走与正式上限相同的满表分支。最后一个编号仍可重复查询、用于分配和释放。新名称登记报告分配失败，未发出新的元数据申请。
- 上游在申请、释放及插入失败回滚时均可重新访问地址表。观察器可在成功事件中遍历已更新的地址表，并向本资源或另一资源申请及释放。失败操作及静止期注销后的操作均未触发观察器。
- 候选按线程抑制嵌套事件。A 的两个回调各向 A、B 申请并释放一次，A、B 各累计丢弃 4 个通知，两张表的实际分配计数完整。每个资源的观察器只能据此还原已送达的事件。
- [成本对照](../../benchmarks/results/2026-12-06-greenfield-p01-tracking.md)记录单线程常态耗时与元数据字节。回调锁外执行已通过重入探针验证。多线程补测见下节。

## 多线程补测与验收结论

[实验提交 58b5c3d1](https://github.com/synchronized/caors-core/commit/58b5c3d1) 让两个线程在同一资源的外层分配回调中会合。两个线程各在回调里完成一次嵌套分配和释放。共送达 4 个外层通知、丢弃 4 个嵌套通知；4 个业务块全部归还。这条用例同时验证同一上下文可以被两个线程并发访问。正式设计采用[按线程抑制嵌套通知的契约](../plans/greenfield/memory-containers.md)。

Windows MSVC /MD、/MT Release 与 [Linux GCC 14、Clang 18](https://github.com/synchronized/caors-core/actions/runs/47620788002) 各通过 19 项测试。[单线程及四线程测量](../../benchmarks/results/2026-12-06-greenfield-p01-tracking.md)覆盖固定负载下真实索引锁的获取耗时。P01 原型的验收项已完成，后续实现可据此采用独立元数据后端。动态卸载仍由 P04 验证。
