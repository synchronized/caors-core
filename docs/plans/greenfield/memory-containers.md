---
document_id: caors.greenfield.memory-containers
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS Memory / Containers 详细设计 v0.07

上位文档：[总体架构](architecture.md)、[全局基础契约](contracts.md)、[Base / Platform](base-platform.md)。本文是候选详细设计，不是实施计划；接口为示意，未编译验证。

## 1. 职责与依赖

Memory 管理原始存储、资源、分配策略、预算及观测，不构造任意业务对象；Containers 管理元素生命周期、容器语义与分配传播。Core 管理擦除对象与逻辑字节缓冲，Identity 管理驻留身份。Frame/Worker 的推进由宿主决定。

```mermaid
flowchart TD
  C[Containers] --> M[Memory]
  C --> B[Base]
  M --> B
  M --> P[Platform]
  P --> B
```

Memory 内部仅使用 STL 与独立资源；禁止引用 Containers、Core、Identity、Diagnostics。公共 API 使用 `caors::memory`、`caors::containers`，Memory 公共头和实现分别平铺在各自的模块目录下。Memory 的 Platform 依赖原则上私有；若公开 Platform 类型必须升级为公共依赖。Containers 公开依赖 Memory、Base。

## 2. 内部结构与依赖白名单

| 组件 | 允许内部依赖 | 责任 |
|---|---|---|
| resource/protocol | 无 | PMR 别名、参数契约 |
| detail/bootstrap | 无 | 独立元数据分配 |
| heap/tags | bootstrap | 标签编号、文本 |
| heap/backend | bootstrap | 原始分配、释放 |
| heap/statistics | bootstrap | 计数及峰值 |
| heap/heap | backend、tags、statistics | 带标签的堆 |
| resource/default | protocol、heap | 固定默认资源 |
| resource/allocator | protocol、default | STL allocator 适配 |
| resource/callback | protocol | 非拥有回调资源 |
| ownership/block | protocol、default | 裸存储所有权 |
| arena | protocol、default、block | 线性/分块分配 |
| pool | protocol、default、block | 固定块/分级策略 |
| virtual | protocol、Platform | 页级 arena |
| tracking | protocol、bootstrap | 装饰上游、跟踪 |
| budget | bootstrap | 独立额度状态 |

表中名称表示逻辑职责；Platform 为外部依赖。预算与 tracking 不互相依赖，组合由调用者完成。默认堆不通过 observer 实现基本计数。私有 bootstrap 不是可替换的公共默认堆。

## 3. 资源与分配协议（M-RES）

- M-RES-01：`memory_resource` 为 `std::pmr::memory_resource` 的别名，保持标准协议；`default_resource()` 返回 Runtime 内固定地址，不受标准 PMR 默认资源切换影响。
- M-RES-02：资源指针非空，显式资源为借用；资源必须活过所有分配、释放和容器。不得默认接管资源所有权。
- M-RES-03：检查 size、alignment、乘加溢出；合法对齐为非零二次幂且后端支持。PMR 失败抛 bad_alloc；非法调用按前置条件处理，外部输入通过 checked/try 边界验证。
- M-RES-04：零字节请求可内部规范化，但向外部资源释放时仍传原请求参数；成功返回可按原协议释放的指针。不可用 nullptr 表示 PMR 失败。
- M-RES-05：资源等价意味着双向释放兼容；自定义有状态资源默认仅自身等价。不得按标签、类型或上游相同判等。
- M-RES-06：callback_resource 保存 context 与 noexcept 释放回调；分配回调失败映射 bad_alloc，用户异常策略须显式约定；context 及代码必须活过资源和所有分配。禁止默认假定线程安全。

```cpp
namespace caors::memory {
using memory_resource = std::pmr::memory_resource;
memory_resource* default_resource() noexcept;
template<class T> class allocator;
}
```

## 4. 默认堆、标签、Bootstrap（M-HEAP）

v0.10.0 支持宿主显式将全局 `operator new/delete` 委托给 CAORS。替换函数由宿主定义，链接 CAORS 时不自动安装。需要统一分配的插件可显式调用同一 Runtime 的堆接口；普通 `new` 的符号解析取决于各模块的链接方式。平台对照见 [P01 实验记录](../../records/2026-12-06-greenfield-p01.md)。

插件需要私有堆时，由插件资源按对象大小和对齐要求取得存储，再用 placement new 或 C++20 原位构造接口开始对象寿命。持有动态内存的成员须显式使用该资源。跨模块返回对象时，宿主持有不透明句柄，通过插件提供的销毁入口析构并归还原始存储；构造失败也须归还存储。资源和销毁入口所在的模块须活过所有相关对象。未显式接入的普通 `new` 沿用平台链接行为。

默认堆的原始块采用独立于全局替换函数的平台对齐分配后端。后端成对使用，不能混用 aligned new/free。堆 API 与 PMR API 分离：堆可在内部记录释放元数据，PMR 仍要求匹配原始参数。禁止通过读取任意指针前方内存验证外部指针。调试错误检测不是对非法指针的安全保证。

初始化顺序：独立 bootstrap → 后端及统计 → 默认资源 → 按需标签表 → 上层资源。默认资源初始化不得调用标签注册、日志或 Identity；默认标签为保留整数常量。标签表等内部元数据直接使用私有原始后端。该路径绕开全局 `new/delete`、默认堆统计及观察器，原始分配失败必须回滚到可重试状态。

标签使用 Runtime 内整数编号，0 为默认标签；文本由 Memory 自己保存，注册按文本去重并同步，失败不发布新编号。编号耗尽拒绝注册，不回绕。限制标签数量与文本长度，禁止每帧动态生成标签。查询使用调用方缓冲区或固定寿命视图；不返回 Containers 类型。标签不持久化、不跨 Runtime 比较。

默认资源与标签服务候选采用 Runtime 寿命，进程退出可明确不析构；可卸载 Runtime 必须先完成全部资源、标签视图和代码借用的清理。默认堆并发安全，其他资源不继承此保证。

## 5. 裸内存所有权（M-BLOCK）

`memory_block` move-only，保存 address、requested_bytes、alignment、resource。默认空块不拥有分配；成功的零字节分配仍可能拥有释放责任，不能仅以 size 判断空状态。移动构造/赋值转移全部元数据，赋值先释放旧块；析构不抛异常。`reset()` 释放一次并置空；`release()` 返回完整释放描述而非裸指针，接收者负责配对释放。借用 span 在 reset、释放或块销毁后失效；移动本身不移动存储。块不负责构造或析构对象，不支持隐式复制或增长；增长由 Core byte_buffer 或容器负责。

## 6. Arena（M-ARENA）

| 类型 | 语义 | 线程模型 |
|---|---|---|
| linear_resource | 调用者缓冲或拥有固定块，线性分配，耗尽失败 | 外部同步 |
| arena_resource | 上游分块增长，单次释放不回收 | 外部同步 |
| scoped_arena | checkpoint 的 LIFO 回滚守卫 | 同一所有者线程 |
| virtual_arena | 地址预留、按页提交、线性推进 | 外部同步 |

对齐计算使用实际地址及剩余容量，检查溢出；分块增长上限、超大请求策略和保留策略由配置明确。上游分配失败不推进游标、不发布新块。checkpoint 包含资源域及代数、块位置、偏移；禁止跨资源或跨 reset 使用，回滚必须遵守 LIFO。reset/rollback 前调用者先析构对象、结束所有借用；不自动调用析构。PMR deallocate 可以不回收空间，但调用方仍须遵守匹配参数与寿命。reset 后不得再对旧分配调用 deallocate，包括容器析构。Frame/Worker Arena 是宿主使用模式，不建立全局帧时钟或线程池依赖。

任务或加载批次持有 `virtual_arena`，临时容器从该资源分配。它预留一段连续地址，按需提交完整尾页，全部提交成功后才发布分配并推进逻辑游标。宿主须先销毁依赖对象并结束借用，再重置或释放 arena。reset 可保留已提交页，显式 trim 只回收完全空闲的尾页。Web 等缺少 VM 能力的平台返回 unsupported。

扩容或 trim 失败时根据页状态处理：

- 请求超出预留容量、参数在系统调用前被拒绝，或后端能确认原页状态已保留或恢复，本次请求失败，该 arena 仍可分配。
- 尾页可能已部分改变且无法可靠恢复时，该 arena 停止接纳所有新分配（含现有页内尚可容纳的请求）和后续提交、回收操作。已有分配保持可访问，容器可以照常析构。所有借用结束后，持有者整段释放 reservation。
- 宿主决定是否结束任务或让独立的新批次使用另一个 arena。新区域拥有独立地址范围，原有容器继续绑定原资源。首版只记录停用状态，无需逐页追踪或自动切换资源。

## 7. Pool（M-POOL）

固定块池配置 payload 大小、对齐、每 slab 块数、最大保留量；stride 满足对齐及 freelist 元数据需求。仅接受契约允许的请求，超范围明确失败；不把固定块池伪装为任意 PMR。若提供 PMR 适配器，必须声明拒绝或上游回退策略。分级池按 size/alignment 选择 class，超大或超对齐请求走明确上游路径，释放使用相同分类规则。slab 所有权、块归属及活跃计数须一致；只有全空 slab 可 trim。默认不支持跨线程释放，后续并发版本独立命名并验证 ABA、回收及竞争。池销毁前所有对象及分配必须释放；debug 可检测部分重复释放，但不承诺识别任意非法指针。

## 8. Tracking、统计与观测（M-OBS）

统计区分 requested live bytes、reserved bytes、committed bytes、metadata bytes、allocation count、peak live bytes；不得把上游与下游统计直接相加当作进程总量。并发计数逐项采样不是一致快照；需要一致快照时显式同步并说明阻塞。计数溢出策略不得静默回绕。

tracking_resource 装饰指定上游，记录地址、原 size/alignment、标签及可选序号。索引使用 bootstrap；若严格跟踪模式下记录插入失败，释放刚取得的上游分配并报告失败，不返回未登记块。释放先验证合法记录并移除，再调用上游；不得持索引锁调用上游或 observer。普通观测可丢弃事件，但必须计数，不能将采样事件当完整泄漏记录。资源析构时存在活跃块为契约违反，不隐式释放未知业务对象。

observer 采用轻量 context + noexcept 函数指针；分配成功/释放事件定义为逻辑操作，不保证跨线程全序。候选初版仅允许在资源静止时安装、注销，避免在途回调寿命竞争；后续动态注销需独立同步协议。回调在索引锁外执行，可使用独立缓冲。同一 Runtime 内，线程执行内存观察器期间，向任何已安装观察器的资源申请或释放都照常记账，对应资源累计丢弃的嵌套通知。线程退出回调后恢复通知；不同线程可并发回调，同一上下文的同步由观察器负责。无 observer 不格式化文本、不额外分配。Diagnostics 适配放 Integration。

## 9. 字节预算（M-BUDGET）

预算只管理约定字节额度，不代表 RSS、GPU 或资产缓存。`try_acquire(bytes)` 原子检查 remaining 并扣减，失败不修改额度；返回 move-only ticket，析构归还一次。零额度请求有明确成功语义。候选 ticket 持有共享控制状态，允许超越预算外壳寿命；控制状态使用 bootstrap，引用计数并发安全，避免依赖 Core。v0.10 由场景在接收任务时发放额度，卸载时停止接收，在途凭证继续归还。预算保持固定上限。预算对象的独立关闭入口延期：目前没有需要在预算内部拦截追加申请的业务调用方；若实际分阶段加载需要这项保证，再评估关闭与并发申请的契约。此项不阻塞 v0.10 验收。[游戏侧用法](../../reference/memory.md#字节预算)若预算用于分配，先申请额度，分配失败归还，释放后归还；上游实际保留字节与请求字节不得混淆。

## 10. Allocator 与容器传播（C-ALLOC）

`memory::allocator<T>` 是状态型标准 allocator，保存非空资源指针。默认构造使用 CAORS 固定默认资源；跨 T 转换保留资源；allocate(n) 检查 n*sizeof(T)，按 alignof(T) 分配；deallocate 使用原 n。相等比较调用资源等价协议。`is_always_equal=false`，三个 propagate traits 均为 false；普通复制构造通过 select_on_container_copy_construction 选择 CAORS 默认资源。普通移动构造继承源资源，指定 allocator 的移动在不等价时逐元素构造。赋值保留目标资源。

| 操作 | 资源 | 成本/失败 |
|---|---|---|
| 普通复制构造 | 默认资源 | 可能分配、复制失败 |
| 指定资源复制 | 指定资源 | 同上 |
| 普通移动构造 | 源资源 | 依容器语义，不统一承诺 noexcept |
| 指定资源移动 | 指定资源 | 不等价时逐元素移动 |
| 复制/移动赋值 | 目标资源 | 不等价移动可能部分修改源 |
| swap | 等价资源 | 不等价为前置条件违反 |

v0.10 沿用标准容器的 swap 前置条件。调用方若无法静态保证资源等价，应先比较两端的 `get_allocator()`，仅在相等时交换。本版不增加 `checked_swap`。

首版保证同一套分配器内的嵌套传播。插件需要将容器及其字符串放入私有堆时，给 `caors::vector<caors::string>` 或 `std::pmr::vector<std::pmr::string>` 的外层构造函数显式传入该资源。CAORS 复用 C++20 `std::uninitialized_construct_using_allocator`，包括 pair 成员以及声明兼容 allocator 的用户类型。普通复制会选择各体系的默认资源；需要复制到插件私有堆时，复制构造必须显式传入目标 allocator。

混用 `caors::vector<std::pmr::string>` 时，调用方负责元素所借用资源的寿命。跨资源移动外层容器后，元素仍可能引用源堆。首版不承诺跨体系自动传播，也不增加禁止混用的模板限制。以后若游戏或工具链出现同体系组合无法满足的实际需求，再评估跨体系支持。验证见 [P02 插件私有堆实验](../../records/2026-12-06-greenfield-p02.md)。

## 11. 标准容器（C-STL）

`containers::vector/string/deque/list/map/set/unordered_map/unordered_set` 优先 alias 到 STL + CAORS allocator，保留标准复杂度、失效与异常语义。不得为了统一命名包装全部 STL；默认 hash/equal 使用标准契约，持久哈希不依赖它。公共头自包含，不依赖 Core/Identity。提供显式 resource 构造示例，不使用全局 using namespace。跨资源赋值不保证强异常安全，依标准容器和元素能力声明。

## 12. 专用容器（C-SPECIAL）

`static_vector` 和 `ring_buffer` 为后续候选。下表保存候选语义，[版本计划](../greenfield-architecture.md#候选能力的延期条件)维护恢复条件。

| 类型 | 候选语义 | 失效与成本 |
|---|---|---|
| small_vector<T,N> | 内联 N 个元素，超出使用指定资源 | 扩容使引用失效；内联移动改变地址 |
| static_vector<T,N> | 固定容量，不动态分配 | 满载显式失败；元素构造仍可能分配 |
| stable_vector<T> | 分块稳定地址，按需提供 | 擦除仅使对应元素失效；迭代器另行定义 |
| slot_map<T> | 稠密存储与槽索引、generation | handle 稳定不等于指针稳定；swap-remove 可移动元素 |
| ring_buffer<T> | 固定容量 FIFO，默认不覆盖 | 满/空显式状态；非并发队列 |

small_vector 使用对齐的原始内联存储，只构造活跃元素；N=0 合法。增长先检查容量溢出；可复制或 noexcept move 时优先强保证，否则明确 basic 保证或约束重载。移动时若源为内联必须逐元素；不等价资源不得偷取堆块。clear 保留容量，shrink_to_fit 非强制；回到内联存储会失效引用。static_vector 不提供假装成功的溢出 push；try 接口仅转换容量失败，不吞用户异常。

slot_map handle 由容器定义，不依赖 Identity/Core。句柄包含 32 位 slot index、32 位 generation 和 64 位 domain。容器从同一个 Runtime 自动取得唯一编号，句柄仅在本次 Runtime 的寿命内有效。宿主和共享模块共用该 Runtime。erase 增加 generation，耗尽则退休槽，禁止回绕；clear 使旧 handle 失效。复制默认禁用，移动构造转移域，源表保持空态并在下次插入时取新号。首版禁用移动赋值，元素须可无异常移动构造、移动赋值及析构；删除时用末元素补位，更新它的反向索引。ring_buffer 不隐式覆盖，覆盖策略如需提供另设接口；SPSC/MPSC 属 Execution，不能把普通 ring_buffer 宣称为无锁并发队列。

## 13. 性能、生命周期与验收证据

所有策略说明线程安全、分配次数、复杂度、地址稳定性及保留内存；不承诺硬实时。资源寿命长于容器，容器销毁早于 Arena reset；上游长于下游资源；观察上下文长于回调；动态库长于资源虚表及元素析构代码。不得在 shutdown 后释放依赖已卸载代码的对象。

| ID | 需要的验证证据（尚未执行） |
|---|---|
| V-M01 | 默认资源固定地址、标准 PMR 默认切换不影响 CAORS、跨 DLL 同域 |
| V-M02 | 对齐、零字节、溢出、OOM 注入、释放参数匹配 |
| V-M03 | bootstrap 首次并发初始化、标签耗尽、宿主显式委托与失败恢复 |
| V-M04 | block 移动/reset/release、零字节所有权、构造失败清理 |
| V-M05 | Arena checkpoint 域/LIFO、增长失败、VM 提交失败与 trim |
| V-M06 | Pool 边界、超对齐、slab 回收、非法释放调试检测 |
| V-M07 | tracking 插入失败回滚、递归 observer、计数及注销寿命 |
| V-M08 | budget 并发额度守恒、ticket 移动、外壳先销毁 |
| V-C01 | allocator traits、跨资源复制/移动/赋值、等价 swap |
| V-C02 | nested uses_allocator、pair、用户构造异常、默认资源选择 |
| V-C03 | small_vector 非平凡元素、N=0、溢出、异常与失效；static_vector 部分延期 |
| V-C04 | slot_map stale handle、跨域、代数耗尽、移动与异常 |
| V-C05 | 延期至 ring_buffer 立项后验证回绕、满空和非平凡析构 |
| V-PERF | 对比 STL/PMR 基线：分配吞吐、p50/p99、峰值保留、碎片、观测开关成本 |

基准记录平台、编译器、优化级别、线程数、分配分布、随机种子和资源配置；阈值待真实引擎负载确定。测试应覆盖 sanitizer 可用平台及故障注入，不以 debug 断言替代 release 行为验证。

## 14. 待评审决策

1. 独立原始后端的成本、宿主与插件的可选接入形式。
2. allocator 在已测 STL 的同体系嵌套传播见 C-ALLOC；新增跨体系支持需提出具体调用场景。
3. Arena checkpoint 失效实现。VM 区域所有者遵循 [Platform 释放契约](base-platform.md#35-虚拟内存p-vm)。
4. Pool size class、slab 策略与并发版本是否必要。
5. 预算控制状态与 observer 静止安装限制是否满足宿主需求。
6. stable_vector 是否有真实需求；slot_map 的域与元素约束见上文。

本版仅细化候选设计，未修改仓库、未执行 C++ 编译、测试或基准。后续 Identity/Core 设计必须遵守资源借用、裸存储与对象生命周期分离；若原型推翻契约，先修订上位文档。
