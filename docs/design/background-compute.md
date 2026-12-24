<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 后台计算接口草案

**状态：待评审。** 以下接口和 CMake 目标均为候选。[独立实验](../../tests/experiments/background/CMakeLists.txt)不随常规 CAORS 包安装。实验使用 CMake 操作列表和两个请求槽，覆盖多操作分派、轮询与协程共用服务及预算。实验中排队取消直接返回轮询结果，正式接口的独立完成队列仍需验证。

## 宿主如何使用

Granit 查看器需要在等待贴图时继续绘制。Gneiss 可在准备网格时把独立的顶点、索引和布局参数交给后台。读文件、检查场景世代、采用结果、上传 GPU 和维护缓存均由宿主负责。

一个宿主实例持有一个服务。首版允许一个在途操作，等待项数和字节数均有界。宿主在固定线程接纳、取消、推进和关闭。服务不创建全局线程池，不阻塞等待 Worker，不在提交栈执行计算或调用业务回调。

```cpp
// 候选伪代码。初始化时选择一种后端，失败时由应用选择回退方式。
namespace bg = caors::background;
auto created = bg::open(backend, operations, options);
if (!created) return report(created.error());
auto compute = std::move(*created);

// 每轮由宿主推进。启动期间也要推进，只有 ready 才接纳。
compute.poll(frame_budget);
while (auto completed = compute.try_receive()) {
    adopt_or_discard(std::move(*completed));
}
```

| 候选接口 | 约定 |
| --- | --- |
| `status()` | 区分 starting、ready、unavailable、closing 和 drained，保留不可用原因。创建 Worker 后须等待握手。 |
| `try_submit(op, input, limits)` | 返回 `result<ticket, bg::submit_error>`。接收具名 `caors::byte_buffer&`，仅在接纳成功后移走输入。 |
| `poll(frame_budget)` | 返回本轮推进计数。按项数和回拷字节数限制工作量。已接纳的单个超帧结果允许独占一轮并报告超额，不能永久堵住队首。 |
| `try_receive()` | 返回 `std::optional<completion>`。只领取轮询出口的终态，包含票号与 `result<output, compute_error>`。 |
| `cancel(ticket)` | 返回是否赢得取消仲裁。过期、异实例或已结算票号返回 false。 |
| `close()`、`drained()` | 幂等停止接纳并请求取消。宿主继续驱动直至服务排空。已交给应用的输出可以晚于服务释放。 |

每个请求只选一种完成方式。轮询适合保留输入重试、按帧上传或显式取消。协程适合已有作用域且可移交输入的操作。

```cpp
// 候选伪代码。轮询路径在接纳成功时记录模型世代。
auto id = compute.try_submit(decode_rgba8, encoded, limits);
if (!id) return handle_rejection(id.error(), encoded);
pending.track(*id, model_generation);
```

```cpp
// 另一条路径，在 caors::task 内调用。等待期间由独立的宿主循环推进服务。
auto image = co_await bg::submit(compute, decode_rgba8, std::move(encoded), limits);
if (!image) co_return report(image.error());
if (generation == current_generation) queue_upload(std::move(*image));
```

协程请求构造时移入输入并借用服务，进入任务作用域后才尝试接纳。宿主须保持服务地址稳定，直至所有未启动请求销毁、等待结束且服务排空。关闭后才启动的请求返回已关闭。两段示例各自拥有独立输入。

## 组件与操作声明

建议验证两个可选消费目标。组件划分不决定二进制库数量。

- `caors::background` 依赖 Execution，提供非协程服务。Native 借用宿主指定的后台执行器。普通 `executor_ref` 无法证明任务离开宿主线程，必须验证实际执行线程，误投主队列时拒绝计算。
- `caors::background_async` 组合 Background 与 Async，提供自由函数 `bg::submit`。核心不包含协程类型。两种出口复用同一服务、同一队列和同一份预算。
- 保持[执行与协程](../reference/tasks.md)及 [Jobs](../reference/jobs.md) 的依赖方向。独立 Wasm 实例不接收任意 `work_item`、对象指针、注册表或作业图。禁止占住同一池的线程等待后续任务。

首版按应用静态声明操作，先验证字节边界。每项声明包含应用内唯一的固定宽度编号、格式版本、输入输出上限和计算入口。宿主与 Worker 共享编号及格式描述，函数地址只存在于执行侧。构建时检查重复编号，握手比对协议版本与清单摘要。编码与校验归应用，无需全局注册或 Meta。

以贴图为例，输入为拥有的压缩字节，输出需携带明确字节序的宽、高、行跨度和 RGBA8 像素。先检查维度、乘法溢出和输出上限，再解码，接收侧复核实际长度。色彩空间由宿主决定。[解码探针](../../tests/experiments/background/compare/decode.cpp)仅验证已知尺寸的方图。网格操作还需声明顶点布局、索引宽度和坐标约定，不能借用场景对象。

## 所有权与背压

1. 接纳前检查状态、操作版本、单项上限、槽位和完成出口。对输入容量、输出上限、临时空间和桥接副本做溢出检查。失败时归还已取得的资源，不产生后续完成。
2. 优先复用 [memory_budget](../../include/caors/memory/memory_budget.h)。分别取得输入、临时和输出凭证，失败时自动回滚。现有凭证不能原地缩小，首版保守持有输出上限直至输出销毁。避免同一笔容量在已计费的 [byte_buffer](../../include/caors/core/byte_buffer.h) 和服务预算中重复扣款。
3. 执行端只读借用本次输入，返回独占输出并提供匹配的释放方式。跨线程移交前确认资源允许相应线程释放，禁止跨挂起点借用临时分配区。逻辑额度不能保证第三方解码器、Wasm 堆或进程物理峰值。
4. 实际计算结束后释放输入和临时额度。待领取输出和协程结果继续持有输出凭证。`output` 只移动，通过 `view()` 临时借用。上传借用像素时保留所有者至上传完成，或先取得宿主额度再转移。
5. Native 释放器及其代码、资源与所属 runtime 必须活过最后一个结果。卸载插件前检查服务活动和外部结果两项。遵循[模块边界](../concepts/module-boundary.md)与 [API 稳定性](../reference/api-stability.md)。

## 终态、错误与关闭

接纳时将唯一完成出口与请求槽绑定。票号区分宿主实例、服务世代和请求序号，序号耗尽前停止接纳。模型世代另由应用管理。[实验适配器](../../tests/experiments/background/async.h)随槽位保存完成源，避免票号取模冲突。例如票号 1 正运行，2 排队后撤销并立即释放槽位，此时 3 可以与 1 同时存活，两者对 2 取模相同。完成记录须独立限额，记录满时拒绝新请求。

| 事件 | 可观察结果 | 回收条件 |
| --- | --- | --- |
| 未接纳 | 区分未就绪、已关闭、未知操作、超限、队列满和额度不足 | 轮询输入归提交者，协程输入由请求对象释放 |
| 接纳后投递失败 | 一次计算失败，保留底层执行器错误 | 确认未启动后归还额度 |
| 排队取消 | 立即移除并结算取消 | 回收输入，保留完成记录直至被领取或丢弃 |
| 运行中取消 | 宿主在终态发布前可标记丢弃，已发布的结果保持不变 | 等实际返回或 Worker 终止后才结算并复用写入区 |
| 协程撤回观察 | 只结束该次等待，保留观察失败原因 | 生产端继续跟踪真实终态，迟到结果释放一次 |
| Worker 丢失、超时、非法回执 | 隔离失效实例，未结算请求各失败一次，忽略旧世代和重复消息 | 解绑、终止并释放宿主记录，显式重启创建新世代 |

协程适配通过 ADL `caors_as_task` 在实际任务作用域内调用 `make_unique_completion`，登记成功后再提交。请求对象构造时已取得输入，不能依赖拒绝后重用原对象。生产端由完成出口持有，使用现有 `observe()` 恢复语义，不重复预约续体。候选等待结果为 `result<output, failure>`，其中 `failure` 按阶段保留 Async 登记错误、观察错误、服务拒绝、计算失败与操作领域码。撤回后工作可能仍在运行，不能据此自动重试。

关闭期间仍需独立驱动服务和原执行器，不能在浏览器主线程同步等待。停止接纳后取消队列，处理在途回执，丢弃未领轮询结果，兑现协程生产端。待服务无任务、写入和待发布记录后再销毁。宿主最后排空作用域并停止自有执行器。Native 超时仅作诊断，不能强杀借用线程或提前回收仍在使用的存储。Web 的 [Worker 终止](https://developer.mozilla.org/en-US/docs/Web/API/Worker/terminate)不保证执行清理代码，宿主不能等待最后一条确认消息。

## 构建和验证

```cmake
# 候选伪代码。最终应用声明操作，常规消费者无需选择该组件。
find_package(caors CONFIG REQUIRED COMPONENTS background_async)
target_link_libraries(viewer PRIVATE caors::background_async)
caors_add_compute_module(viewer_compute
  HOST viewer
  MANIFEST operations.json
  SOURCES decode_rgba8.cpp prepare_mesh.cpp)
```

Native 将入口编译到宿主。Web 生成独立计算目标、静态 Worker 和带版本的资源清单。安装包提供构建函数，支持显式资源 URL 和子目录部署。保留[单线程 Web 基线](../guides/emscripten.md)，不向其他目标传播线程选项和 JS。消息只[转移独立缓冲区](https://developer.mozilla.org/en-US/docs/Web/API/Web_Workers_API/Transferable_objects)，不转移 Wasm 线性内存。堆扩容后重新取得视图并验证偏移和长度。

正式接入前需要以下证据。

- [安装消费探针](../../tests/experiments/background/consumer/main.cpp)仍需补齐启动超时、关闭期间主循环停止普通帧与世代回绕。每个已接纳请求只结算一次，释放全部输出后额度归零。
- [浏览器对照](../../tests/experiments/background/compare/CMakeLists.txt)扩展到真实非方图、损坏输入、受限内存与完整 Viewer。相同设备和样本分别记录冷启动及至少 30 轮热态，比较专用 Worker 与通用桥的端到端 p95、主线程帧间隔、堆峰值、上传和首帧。热态开销初步目标不超过 10%，未覆盖的浏览器单独标注。
- 两个真实安装消费者各增加第二个操作，无需修改通用驱动或编写业务 JS。验证清单错配、子目录部署、无跨源隔离、脚本加载失败、应用卸载与重新进入。普通消费者的依赖不变。
- 若只有启动、传输和错误处理值得共享，收敛到构建辅助与 Worker 桥。只有两个消费方都需要相同的接纳、预算、取消和结果契约时，再确认正式组件与公共接口。
