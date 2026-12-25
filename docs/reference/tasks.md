<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Execution 与 Async

普通的有界投递、轮询、线程池和定时器属于 Execution。需要返回值、等待完成或取消的任务由 Async 运行时持有。

手动执行器、串行执行器和线程池均可按实例启用任务计时，见[追踪任务和游戏作用域](diagnostics.md#追踪任务和游戏作用域)。

## 后台计算

请求 `find_package(caors CONFIG REQUIRED COMPONENTS background)`，链接 `caors::background`，包含 [service.h](../../include/caors/background/service.h)。适用于需要独占输入、限制在途字节并按帧领取输出的 CPU 操作。Native 使用宿主执行器，单线程 Web 使用独立 Worker。

### 声明操作与接纳

`caors::background::service` 在创建线程上串行使用，所有调用均不可重入。构造时复制操作表，借用执行器。每项声明包含非零模块内编号、非零输入及输出上限，以及无异常的计算函数。同一编号只能出现一次。空表或非法声明抛出 `std::invalid_argument`，禁用异常时终止。预分配操作只能在调用期间借用两个区间，成功时返回写入的字节数，失败时返回应用错误码。

```cpp
// 片段。pool 是宿主持续驱动的后台执行器，decode 已匹配 compute_fn。
namespace bg = caors::background;
constexpr bg::operation_id image{1};
const bg::operation operations[]{{image, 16u << 20, 64u << 20, decode}};
bg::service compute{caors::executor_ref{pool}, operations, 128u << 20};
auto id = compute.try_submit(image, encoded, {16u << 20, 8u << 20});
```

提交空输入、未知编号、非法长度、名额或预算不足均会拒绝。失败时保留原输入，不产生完成。成功时移入 `byte_buffer` 并返回票号，原有输入别名不得再使用。输入使用的资源和预算须保活到结算。工作集按输入容量、输出上限和临时字节估计计费，临时额度不约束操作内部的实际分配。

### 独占结果

可直接写入目标缓冲区时使用 `compute_fn`。第三方库自行分配结果时，通过 `operation::owned` 注册 `owned_compute_fn`。两类入口可以混用，每个操作只提供一个入口。Web 宿主和 Worker 共用下方的 C++ 模块声明。

```cpp
// 片段。两个入口由应用实现。
namespace bg = caors::background;

caors::result<std::size_t, std::uint32_t>
prepare_mesh(std::span<const std::byte> input, std::span<std::byte> output) noexcept;

caors::result<bg::owned_bytes, std::uint32_t>
decode_rgba8(std::span<const std::byte> input, std::size_t output_limit) noexcept;

constexpr bg::operation operations[]{
    {{1}, 1048576, 2097152, prepare_mesh},
    bg::operation::owned({2}, 4194304, 16777224, decode_rgba8)};
```

独占操作只在调用期间借用输入，分配前按请求的 `output_limit` 校验所需容量。以下为解码成功后的交接片段，`raw` 是解码库分配的像素，`header` 是按约定字节序编码宽高的 `std::array<std::byte, 8>`。

```cpp
caors::unique_ptr<std::byte> pixels{
    reinterpret_cast<std::byte*>(raw),
    {nullptr, [](void*, void* p) noexcept { stbi_image_free(p); }}};
return bg::owned_bytes::adopt(std::move(pixels), size, capacity, header);
```

- `adopt` 接管整块存储和释放器，按值复制可选的头部，最多 32 字节。不得交出输入或栈内存。释放器须匹配分配方式，可在任意线程调用。回调代码、上下文和所属动态库须保活到结果释放。
- `size` 是已初始化长度，不得超过整块容量 `capacity`。空指针只允许二者均为零。头部长度与容量之和不得超过请求上限。违反这些限制时服务销毁交接的存储并报告 `invalid_output`。操作返回应用错误时自行清理局部资源。
- Native 无头部时直接接管载荷。有头部时在后台额外预留头部长度加 `size` 的额度，拼接成连续字节，释放原块后归还临时额度。接纳后拼接预算不足返回 `compute_errc::budget_exhausted`，分配失败返回 `compute_errc::out_of_memory`。最终结果在释放前保留整个输出上限的额度。
- Web 在 Worker 内把头部和有效载荷直接复制到同一块独立传输区，无需在 Wasm 堆中预分配输出上限或拼接。发送前释放原块，宿主仍预留接收缓冲区。传输分配失败会使 Worker 不可用，按 `worker_lost` 结算。强制终止 Worker 不保证执行析构，依赖清理回调的操作应先排空。

### 推进、取消与关闭

- 一项在途，一项等待。轮询最多保留两个待交付或未领取请求，已发布但未领取的记录也占名额。空闲时立即投递。拒投通过完成记录的 `dispatch` 交付底层错误，误投宿主线程返回 `wrong_thread`，不会执行应用计算。
- 每帧调用 `poll()` 发布终态并投递下一项，随后循环 `try_receive()` 按票号匹配结果。返回长度超过可写区间会收到 `invalid_output`。成功时移动 `output`，用 `view()` 临时借用。上传仍在读时保留所有者。结果可活过服务，最后释放存储后归还输出额度。
- `cancel(ticket)` 首次锁定取消返回 true，拒投、过期、其他服务或重复取消返回 false。推进前即使后台已返回，仍能取消。取消等待项可能先于在途项发布。在途取消不抢占计算。
- `close()` 停止接纳并丢弃未领取记录。继续驱动执行器并调用 `poll()` 直到 `drained()`，然后销毁服务和执行器。执行器不能丢弃已接纳工作。服务析构时若仍有后台工作未返回会终止进程。操作代码与资源的卸载还须遵守[模块边界](../concepts/module-boundary.md)。

### 用协程等待

请求 `background_async` 组件并链接 `caors::background_async`，包含 [background_async.h](../../include/caors/integration/background_async.h)。在宿主线程执行的 `caors::task` 中等待。服务和恢复执行器必须由独立宿主循环推进，不能在等待它们的协程中负责唯一的推进工作。

```cpp
// 片段。input 按值移交，结果所有者随协程返回值一起移动。
caors::task<caors::result<bg::output, bg::failure>>
prepare(bg::service& service, caors::byte_buffer input) {
    co_return co_await bg::submit(service, {2}, std::move(input), {128});
}
```

请求构造时接管输入并借用服务，开始等待时在当前作用域登记独占完成源并尝试接纳。服务须保活至所有未启动请求销毁、等待结束且工作排空。即使拒绝也不退回协程输入。需要重试时优先使用 `try_submit`。

- `failure` 是变体，分别保留登记错误 `caors::submit_error`、观察失败 `caors::operation_failure`、接纳拒绝 `bg::submit_error` 和计算失败 `bg::compute_error`。
- 协程与轮询共用工作槽和预算。协程结果只交给等待者，不占用轮询完成记录。未领取的轮询结果仍持有输出额度。
- 服务接纳后才申请恢复执行器的续体许可。`operation_errc::no_permit` 表示无法继续等待，已接纳的操作仍可能执行。不要据此重试有副作用的操作或释放输入依赖的资源。
- 撤回等待不停止计算。宿主须持续推进，实际终态才释放生产端。关闭时服务取消排队和在途请求，推进至排空后再排空任务作用域。上传尚未读完时，由上传队列保留结果所有者，避免等待撤回后提前释放底层字节。

### 共用 Native 和 Web 操作声明

在[模块头文件](../../tests/installed_package/background_worker/transforms.h)中声明操作。预分配输出使用 `operation_spec`，移交独占输出使用 `owned_operation_spec`。名称是非空静态字符串，只允许小写字母、数字和下划线，模块内唯一。输入和输出上限以字节计，范围为 1 到 2147483647。

```cpp
#include <caors/background/module_service.h>

namespace transforms {
namespace bg = caors::background;
inline constexpr bg::operation_spec invert{"invert", 128, 128};
inline constexpr bg::operation_spec reverse_bytes{"reverse_bytes", 128, 128};
inline constexpr bg::owned_operation_spec transfer{"transfer", 128, 128};
struct module final : bg::compute_module<"transforms", invert, reverse_bytes, transfer> {
  static const bindings implementations;
};
using service = bg::module_service<module>;
}
```

[`compute_module`](../../include/caors/background/compute_module.h) 按声明顺序从 1 分配编号，编号只在当前模块内有效，不应写入存档。具名提交按声明对象检查归属。模块名和操作列表共同决定绑定表类型，即使操作数量相同，不同模块的表也不能互换。

在[实现文件](../../tests/installed_package/background_worker/transforms.cpp)中定义入口函数并完成静态绑定。每个操作恰好绑定一次，入口签名须匹配输出模式，绑定顺序可任意。

```cpp
namespace transforms {
constinit const module::bindings module::implementations = module::implement(
    module::bind<transfer>(transfer_impl), module::bind<invert>(invert_impl),
    module::bind<reverse_bytes>(reverse_bytes_impl));
}
```

模块自动生成握手清单，记录模块名和有序的操作名、容量及模式。宿主与计算实现仍需共享字节布局约定，清单无法检查字节含义。需要接入底层 `bg::service` 时可用 `bg::describe_module<transforms::module>()` 取得只借用静态数据的描述。

[安装包消费示例](../../tests/installed_package/background_worker/CMakeLists.txt)使用 [CMake 构建函数](../../cmake/caors_compute.cmake)。模块名、C++ 命名空间和 CMake 目标名须一致，使用小写字母开头的小写标识符。默认头文件为 `<模块名>.h`，可用 `HEADER` 指定路径。Native 将实现编入宿主，Web 只在独立 Worker 中编译实现。编译选项和依赖应设置到实际编译实现的目标。

```cmake
find_package(caors CONFIG REQUIRED COMPONENTS background_async)
add_executable(sample main.cpp)
target_link_libraries(sample PRIVATE caors::background_async)
caors_add_compute_module(transforms HOST sample SOURCES transforms.cpp)
get_target_property(target_system caors::platform CAORS_TARGET_SYSTEM)
if(target_system STREQUAL "Emscripten")
  caors_install_compute_module(transforms DESTINATION workers)
  install(TARGETS sample RUNTIME DESTINATION .)
endif()
```

```cpp
#include <caors/platform/detection.h>

namespace bg = caors::background;
// 在应用初始化时选择配置，业务模块只接收 config。
#if CAORS_PLATFORM_WEB
const bg::backend config = bg::web_backend{.worker_directory = "workers"};
#else
const bg::backend config = bg::native_backend{caors::executor_ref{pool}};
#endif

transforms::service service{config, 4096};
// ready 后轮询提交，或包含 <caors/integration/background_async.h> 后在任务中等待。
auto accepted = service.try_submit<transforms::invert>(bytes, {128});
auto result = co_await service.submit<transforms::transfer>(std::move(other), {128});
```

同一份 [backend 配置](../../include/caors/background/backend.h)可创建多个服务。每个服务独立管理队列和预算，Web 上各自启动 Worker。服务构造完成后无需保留配置和[模块描述](../../include/caors/background/module.h)，Native 借用的执行器仍须保活至排空。Native 环境构造 Web 服务会失败。

`web_backend{}` 默认从页面所在目录加载 `transforms.<SHA256>.js`。`worker_directory` 设置脚本目录，可省略末尾斜杠，不含查询串或片段。上例部署到 `workers`，对应配置为 `workers` 或 `workers/`。

构建宿主时，Caors 对单文件 Worker 的实际内容计算 SHA256，并将文件名编入宿主。安装时校验文件名和内容是否配套。发布时先部署新 Worker，再切换宿主。仍有旧页面在使用时应保留对应的旧文件。浏览器启动时比对操作清单，文件名本身不提供运行时内容校验。

独立实例之间只传递独立缓冲区，按值复制输入和输出，不能传指针、闭包或资源句柄。无需共享 Wasm 内存。预算除宿主工作集外还计入传输输入长度和输出上限，不代表浏览器物理内存峰值。

- 等待 `status() == bg::service_status::ready` 后再提交。启动中返回 `not_ready`。启动和每次计算各自使用 `web_backend::timeout_ms`，默认 10000 毫秒。
- 清单或协议不匹配、超时、Worker 丢失和非法回执使服务进入 `unavailable`。继续推进以结算在途和等待请求，未取消的工作返回 `worker_lost`。需要重启时关闭旧服务并创建新实例。
- Web 关闭时立即终止 Worker，仍要调用 `poll()` 兑现已接纳的协程请求。不能依赖 Worker 最后一条消息。宿主线程的 `poll()` 每次最多回拷一个结果，大结果仍可能占用整帧。参见[后台计算的验证边界](../design/background-compute.md)。

## Execution 手动执行器

包含 `caors/execution/manual_executor.h`。`caors::manual_executor{4}` 提供四个普通任务席位。续体席位默认在预约时按需分块增长，执行器保留这些块供后续预约复用，销毁时释放。可向多个生产者传递 `caors::executor_ref{executor}`；宿主负责执行器、借用资源及目标代码的寿命。

- **提交与重试**。使用 `work_item` 保存可移动的无异常回调。`ref.try_post(std::move(item))` 成功后移交任务。返回 `submit_error::full` 时可以保留同一个 `item`，等队列腾出席位后重试。`closed` 表示停止接纳，`invalid` 表示空任务。
- **续体容量**。`manual_executor{4, continuation_slots::growing(32)}` 在构造时预留 32 个续体席位，用尽后继续增长。`manual_executor{4, 32}` 将续体上限固定为 32，用尽时预约返回 `submit_error::full`。启用异常的构建中，增长时资源抛出 `std::bad_alloc` 会返回 `submit_error::out_of_memory`。禁用异常时，PMR 分配失败遵循资源的终止策略。兑现许可与归还席位均无需分配队列节点。
- **轮询**。宿主调用 `poll()`、`poll_n(count)` 或 `poll_for(duration)` 执行本轮开始时已入队的任务。各任务按发布顺序执行，回调中新投递的工作留到下轮。并发或重入轮询返回零。时间预算在每个任务开始前检查。
- **预留与关闭**。承诺投递完成回调的操作在启动前调用目标执行器的 `reserve_continuation()`。获得的只移动许可可投递一次，也可析构归还。普通队列已满或已经 `close()` 时，已有许可仍能投递有效任务。关闭后宿主继续轮询，直至 `state() == executor_state::stopped`；未使用的许可、正在发布或执行的任务均会推迟排空。销毁前必须结束所有并发访问，排空任务并归还许可。

[公开接口](../../include/caors/execution/manual_executor.h) · [重试与关闭用例](../../tests/execution/manual_executor/manual_executor_test.cpp)

## Execution 线程池

`caors::thread_pool` 接受 `thread_pool_options`。可指定后台线程数、普通队列容量、续体策略和长期内存资源；可选的 `thread_name` 给 worker 设置调试名称，最多使用 15 字节的完整 UTF-8 前缀。任务按发布顺序出队，多个 worker 的执行和完成顺序取决于调度。

```cpp
using namespace caors;
thread_pool pool{{.worker_count = 2, .queue_capacity = 64, .continuation_capacity = 4}};
executor_ref background{pool};
```

普通提交的重试和预留续体的用法与手动执行器相同。容量限制计入已接纳、正在发布或等待出队的任务。worker 取走任务后，普通席位可供生产者重用；直到回调执行完且捕获对象析构，该任务才算排空。

- 任意线程均可调用 `close()`，包括正在执行回调的 worker。关闭后仍须兑现或释放先前获得的续体许可。
- 若持有[持续执行席位](#持续执行席位与逻辑队列)，关闭后仍可唤醒已有席位。即使席位空闲，线程池也要等它停止才能排空。若由当前线程负责收尾，应在调用 `join()` 前调用 `slot.stop()` 或销毁句柄。
- 池外线程调用 `join()` 会关闭线程池，等待全部工作排空和所有 worker 退出，然后返回 `true`。本池 worker 调用会立即返回 `false`，池的状态与原先一致。析构也会关闭并等待，宿主应先安排好外部许可的归还，随后在池外销毁对象。
- 跨执行器使用时，应先在目标处取得所需的续体许可。若主线程持有许可或负责轮询另一个执行器，应先驱动这些操作，再阻塞等待线程池退出。
- 单线程 Web 可用 `thread_pool::supported()` 判断后台线程可用性，并以 `manual_executor` 驱动任务。

[线程池接口](../../include/caors/execution/thread_pool.h) · [并发与关闭用例](../../tests/execution/thread_pool/thread_pool_test.cpp)

## Execution 串行执行器

当多个回调要依次修改同一份游戏状态时，可用 `caors::serial_executor` 借用已有线程池或手动执行器。每个实例按任务的发布顺序运行回调，前一个回调及其捕获对象析构结束后才运行下一个。不同回调可以在不同 worker 上执行；需要固定主线程时，以主线程轮询的 `manual_executor` 为底层。

```cpp
using namespace caors;
thread_pool pool{{.worker_count = 2, .queue_capacity = 16, .continuation_capacity = 2}};
serial_executor edits{executor_ref{pool}, 4, 1};
```

- 普通投递同时受本地容量和底层容量限制。返回 `full` 或 `closed` 时，调用方保有原任务。每项任务对应一次底层调度，所以手动执行器的轮询预算同样适用。
- `edits.reserve_continuation()` 成功时已在两层分别预留一个席位。即使随后关闭两层，持有者仍能兑现一次回调；放弃许可会归还两层席位。
- `edits.close()` 只关闭该串行执行器。宿主应保持底层运行，等 `edits.state() == executor_state::stopped` 并结束并发访问后再销毁它。多个串行执行器可共享同一底层，各自独立排空。

[串行执行器接口](../../include/caors/execution/serial_executor.h) · [顺序、重试与关闭用例](../../tests/execution/serial_executor/serial_executor_test.cpp)

## Execution 执行上下文

包含 `caors/execution/current.h`。在三个内置执行器的工作项中，`current_executor()` 返回当前执行器的借用句柄，直到工作项及其捕获对象析构完毕。嵌套执行期间返回最内层执行器，退出该层后恢复外层。工作项外返回空值。投递目标仍由调用方显式指定。

`current_worker()` 返回当前 Execution 线程池及从零开始的 worker 编号。从池内的串行回调调用 `manual.poll()` 时，两层回调看到相同的池和编号，手动回调看到的执行器则是 `manual`。主线程自行轮询时也能查到手动执行器，此时 worker 为空。宿主与模块链接同一份 CAORS 共享库时，共用该线程的上下文。

[查询接口](../../include/caors/execution/current.h) · [嵌套执行与跨模块用例](../../tests/execution/current/host.cpp)

## Execution 定时器

`caors::timer_service timers{64}` 为最多 64 项在途定时任务预留存储。用 `timers.schedule_at(deadline, executor_ref{target}, std::move(item))` 安排一次回调，截止时间使用 `std::chrono::steady_clock`。接纳时同时取得目标的一个续体席位，预约遵循目标的续体策略。接纳失败时，调用方仍持有任务。

- **到期**。服务把工作项投递给指定的执行器。目标关闭后仍能接收先前预留的投递。手动执行器需要另行调用 `target.poll()` 运行回调。
- **取消**。`timers.cancel(handle)` 返回 `true` 表示取回了待调度任务。三参数 `schedule_at` 直接归还许可；若通过第四个参数提供了取消回调，主动取消或关闭服务会使用这张许可，将取消回调排到原执行器。若到期方已经取走任务，取消返回 `false`。句柄只在原服务存活期间使用。当前实现使用最小堆调度到期任务，按句柄取消需要线性时间。
- **驱动**。原生后台线程等待最近的截止时间，更早的任务入队会将其唤醒。单线程 Web 宿主每轮先调用 `timers.poll(limit)` 投递最多 `limit` 项，再按帧预算轮询目标执行器。未来截止时间不会阻塞轮询。
- **关闭**。`timers.close()` 停止接纳并取消仍待调度的任务。已经取走的任务可继续投递。宿主应先结束对定时服务的并发访问并销毁服务，再完成目标执行器的排空和销毁。用来保存工作项的资源和回调代码须活过工作项。

[定时器接口](../../include/caors/execution/timer_service.h) · [原生到期与取消用例](../../tests/execution/timer_service/timer_service_test.cpp) · [Web 分批轮询](../../tests/web/platform_test.cpp)

## Async 任务与结果

包含 `caors/async/runtime.h`。返回 `caors::task<T>` 的协程延迟启动。用 `runtime.root_scope().spawn(std::move(task), executor_ref{queue})` 启动根任务。接纳失败时可保留任务重试。成功后运行时追踪活动操作，根任务释放协程帧后才公布结果。丢弃返回的 `join_handle<T>` 不会取消工作。

- **取结果**。在同一运行时中用 `co_await std::move(handle)` 取得一次结果。宿主可先检查 `ready()`，再用 `std::move(handle).get()` 读取；未完成时读取报错。业务错误可作为 `task<result<T, E>>` 的值返回。未捕获异常在读结果时重抛；无人观察的异常在最后一个结果所有者释放时交给运行时配置的处理函数，默认终止。
- **切换执行器**。子任务继承父环境，`co_await caors::schedule_on{target}` 显式切换。切换前取得目标席位，并在需要时预留返回父执行器的席位。预留失败时返回提交错误，协程仍在原执行器上。等待未完成的操作也需要一个续体席位，预留失败通过等待表达式报告错误。
- **取消与关闭**。`handle.request_cancel()` 只向这项操作请求取消，`runtime.request_cancel()` 向整组根任务请求取消。尚未开始的协程在首次调度时跳过协程体并释放帧；运行中的协程可通过 `co_await caors::this_coro::cancellation_token{}` 取得令牌并自行清理。确认取消后读取结果会抛出 `operation_cancelled`。关闭接纳后继续驱动执行器并兑现外部生产者，直到 `runtime.drained()`。
- **所有权**。运行时和借用的执行器须活过相关工作；运行时配置的内存资源和实现模块还须活过最后一个结果句柄、回调及其释放过程。协程帧的资源在创建任务时选定，操作状态与等待者列表使用运行时配置的资源。禁用异常时，读取失败结果会触发致命诊断。

### 异步字节预算

包含 [caors/async/budget.h](../../include/caors/async/budget.h)。`caors::budget_queue queue{1024, 8}`
创建独立的 1024 字节预算，最多允许 8 个请求排队。任务内用
`auto grant = co_await queue.acquire(256);` 申请。成功时 `*grant` 是独占的
[额度凭证](memory.md#字节预算)，在用量实际结束后销毁或移交。凭证本身不分配存储。
对同一笔用量再传入预算让缓冲区自行申请，会重复计费。

- `acquire` 返回惰性任务。按任务实际入队顺序处理，队首额度不足时，后续小请求也等待。
  `queue.budget()` 返回队列存续期间可借用的同步预算，可用于查询、调整或接入缓冲区。
  同步申请绕过队列，需要公平性时应统一从异步入口申请。
- 默认超过上限的申请返回 `oversized`。降额会结束使用默认策略且超过新上限的等待，不撤销已授予额度。
- 显式调用 `queue.acquire(bytes, budget_limit_policy::wait_for_growth)` 可以等待增额。
  首次超限和排队期间降额都保留等待资格。请求占用一个等待名额和续体许可，保持严格 FIFO，
  队首不足时后续小请求也不会越过它。宿主应从队列之外增额或发起取消、关闭，避免循环等待。
  归还、升额和撤回队首都会推进队列。先扣除额度，再解锁并向原执行器投递续体。
- 只有需要挂起时才要求有等待名额和可用的执行器许可。相应失败分别为 `full` 和
  `no_permit`。等待节点保存在协程帧内，不从业务字节预算扣费。
- 等待期间收到停止请求返回 `cancelled`。队列 `close()` 或析构使等待中及后续的异步申请
  返回 `closed`。授予、撤回、关闭中先确定的结果生效。已授予的凭证即使尚未恢复也保留，
  丢弃结果时自动归还。尚未开始执行的根任务仍遵循运行时的取消规则。
- 队列关闭不会关闭同步预算或执行器。宿主仍须驱动已接纳的续体直到排空。

### 协程帧的内存资源

普通 `task<T>` 在需要动态分配帧时使用 `caors::default_resource()`。要把某个脚本的帧计入专用内存预算，可在协程签名中声明一个按值传递的 `caors::frame_resource` 形参，调用方直接传入 PMR 资源。普通业务参数可以继续使用 `memory_resource&`。

```cpp
caors::task<int> read_texture(caors::frame_resource,
                                     caors::shared_operation<int> texture) {
  co_return *(co_await texture);
}

auto task = read_texture(scene_memory, texture);
auto handle = scene.spawn(std::move(task), game_executor);
```

资源只负责这次调用产生的帧。子协程在各自创建时选择资源。启用异常时，创建帧所需的分配失败会在调用点抛出 `std::bad_alloc`，此时任务尚未提交。编译器省略动态分配时，资源不会收到该次分配请求。

动态帧分配按默认 new 对齐和 promise 对齐两者中的较大值申请。C++20 的协程分配接口没有传入局部变量所需的额外对齐；若跨挂起点保存此类对象，请单独按所需对齐分配对象并在帧中持有它。

显式资源须活到帧销毁，并支持实际分配、释放的线程。未提交任务由持有者释放；已启动的根任务在结果句柄就绪前释放帧。若资源只供场景使用，销毁前须先排空场景并销毁另外持有的未提交任务。

### 等待一组工作

用 `auto group = runtime.root_scope().make_child()` 建立子作用域。用 `group.spawn(...)` 启动任务，用 `make_completion<T>(group)` 登记属于该组的外部工作。每项工作同时计入所有祖先。父级关闭后，后代也会拒绝新工作；父级请求取消会向后代传播。父作用域须活过子作用域，作用域析构前须排空。

父任务可先调用 `group.close()`，再 `co_await group.join()`。组内任务、后代任务和外部生产者都完成清理后，每个等待方回到自己的执行器。空组可以立即返回；接纳仍开放时，返回后可能再有新工作加入。等待期间请求取消仍会等到清理结束。等待自身或祖先会形成自等待，因此和跨运行时等待一样，会报告 `std::logic_error`。任务异常仍由各自的 `join_handle` 读取。

场景脚本登记在各自场景的子作用域，共享资源加载登记在资源管理器的作用域。卸载场景时，宿主先调用 `scene.close()` 和 `scene.request_cancel()`，继续驱动游戏执行器，由场景外的任务等待 `co_await scene.join()`。汇合后即可销毁场景对象，其他场景仍可使用同一份加载结果。正在运行的脚本到达取消检查点或自然返回后才能排空，卸载可能跨帧。[场景卸载用例](../../tests/async/runtime/runtime_test.cpp)

### 睡眠与超时

包含 `caors/async/timer.h`，并用 `async_runtime rt{{.timers = &timers}}` 借用宿主的 `caors::timer_service`。定时服务及目标执行器须活过定时回调。单线程 Web 宿主每轮驱动 `timers.poll()` 和目标执行器。每个在途定时操作占用一个定时器席位和一个目标执行器续体席位，预留失败会报告错误。

- `co_await sleep_for(20ms)` 从任务实际开始计时。`sleep_until(deadline)` 使用单调时钟的绝对时间。截止时间已过时可立即返回。取消睡眠或关闭服务会在原执行器上报告 `operation_cancelled`。
- `co_await with_timeout(std::move(task), 100ms)` 在期限内转交子任务的值或异常。到期后向子任务请求取消，等它退出并完成定时回调清理，再报告 `operation_timed_out`。非正时长直接报告超时，子任务不会启动。父任务取消或服务关闭时，通过同一清理路径报告 `operation_cancelled`。
- 计时回调由执行器调度。若子任务长时间占用执行器，包装任务在子任务返回时也会检查截止时间。若子任务在清理时等待外部 I/O，实际返回时间可以晚于截止时间。共享 I/O 的单个等待者撤回后，生产者仍由其所属作用域追踪。

无异常调用方可使用 `try_sleep_for`、`try_sleep_until` 和 `try_with_timeout`，返回
`task<async_outcome<T>>`，睡眠时 `T` 为 `void`。定时服务未配置、已关闭或席位不足时返回
`timer_rejected`，`submission` 保存对应的 `submit_error`。已接纳后取消返回 `cancelled`。
超时返回 `timed_out`，正在执行的子任务仍需响应停止请求并完成清理。
业务层的 `result` 保持在成功值内。非抛出入口不改变协程帧分配和子任务自身的失败约定。

### 组合已启动的任务

包含 `caors/async/when.h`。`co_await when_all(a, b)` 等到所有输入都已释放任务帧，包括取消和失败的任务。`co_await when_any(a, b)` 返回先观察到终态的输入下标，从零开始；登记前已有多项就绪时返回其中最靠前的一项。两者都接受同一运行时内已启动的左值 join 句柄，支持不同结果类型，只需一个等待方续体席位。空的 `when_all()` 立即完成。

同类外部操作可传入 `std::span<const shared_operation<T>>`，例如
`co_await caors::when_any<int>(operations)`。调用时复制观察所需的状态，原数组可在任务启动前释放。
复制数组和创建任务可能分配。动态 `when_all` 返回 `async_outcome<void>`，
动态 `when_any` 返回 `async_outcome<std::size_t>`。空数组对前者表示完成，对后者返回 `invalid`。
重复的操作逐个位置计入。登记前已有多个终态时选择最小下标，并发完成时以先到达组合等待的通知为准。
取消组合等待只撤回本次观察，生产者仍须交付实际终态。生产者取消或失败也计入完成。
等待方无法取得续体许可时返回 `no_permit` 并保留 `submission`。

结果和异常仍由原句柄读取。首项就绪或组合等待被取消后，其余任务继续由原作用域保活。若调用方希望停止剩余工作，可显式向相应句柄请求取消，再等待整组清理。`as_result(task)`（头文件 `caors/async/as_result.h`）在启用异常的构建中将任务抛出的异常保存在 `result<T, std::exception_ptr>` 的错误分支，保留业务结果类型。

用 `co_await this_coro::runtime{}` 和 `co_await this_coro::executor{}` 查询协程当前环境；`co_await yield{}` 在同一执行器上重新排队，调用方可检查返回的提交结果。

### 非抛出观察

用 `std::move(handle).try_get()` 读取单消费者结果。尚未就绪时返回
`operation_errc::pending`，句柄仍可使用。就绪后只可消费一次，重复读取返回
`invalid`。在协程中用 `co_await std::move(handle).observe()` 移交观察权。
共享句柄直接调用 `op.try_get()` 或 `co_await op.observe()`，可重复观察。

`async_outcome<T>` 的成功分支保留原值。共享的非 void 结果用
`std::shared_ptr<const T>` 保活。单消费者的非 void 值须支持无异常移动。
例如任务返回 `result<int>` 时，观察成功后仍须判断内层业务结果。
失败分支的 `code` 区分句柄无效或运行时不匹配、尚未就绪、取消、无法取得续体许可和异常。
仅 `exception` 携带异常指针。定时等待还可报告超时和定时服务拒绝，外部完成登记失败返回 `admission_rejected`。该接口覆盖观察过程，创建任务、创建生产端及提交仍有各自的失败契约。

`join_handle` 的观察跟踪任务实际结束。外部操作的观察可单独撤回。
撤回、许可不足或运行时不匹配时，一次性的等待入口已消费，不会自动取消生产者。
无异常调用方应使用上述接口观察正常取消，原有 `get()` 和直接等待仍遵循原来的异常契约。

## 外部完成通知

包含 `caors/async/completion.h`。`make_completion<T>(runtime)` 返回唯一生产端和可复制的等待端。外部线程调用 `try_set_value`、`try_set_exception` 或 `try_set_cancelled`，只有第一个终态生效。每个已挂起的等待者通过自己的预留许可回到等待时的执行器。提前完成的结果可直接读取。多个等待者共享只读结果，非 void 类型返回 `std::shared_ptr<const T>`。宿主异步回调通过这个入口接入，以便运行时统一管理挂起帧。

单消费者使用 `make_unique_completion<T>(runtime)` 或传入具体作用域。
返回的生产端仍为 `completion_source<T>`，消费端 `unique_operation<T>` 只支持移动。
通过非抛出观察转移凭证等独占值。完成与等待撤回在同一把锁下决定是否交付。
完成先发布时，即使等待者还没有恢复也能取得结果。撤回先发生时，后端仍须保活写入区并报告实际终态。
生产端报告后不再持有结果。无人领取的值随最后一个状态引用释放，可能在完成线程销毁。
有特定释放线程要求的资源应由所属执行域安排清理。

生产端的终态提交可并发竞争。等待者撤回后，生产端仍可成功提交一次。
`try_set_exception` 收到空异常指针时返回 `false`，不会消耗完成权。
带值的 `try_set_value` 返回 `true` 表示取得完成权。启用异常时，若构造结果抛出异常，
等待端通过 `observe()` 可观察到 `operation_errc::exception`，生产端无需再次提交。
移动或析构生产端前必须结束并发访问。
只有确认外部工作已停止后才能放弃生产端，析构时的兜底取消无法停止外部设备。

两个任务等待同一次外部读取时，取消其中一个任务会唤醒该任务，在其执行器上通过 `operation_cancelled` 结束本次等待。另一个任务仍可收到读取结果。若结果已经发布，即使等待者尚未恢复，仍读取该结果。即使最后一个等待者撤回，运行时也继续将外部生产者计入活动操作，直到生产端报告终态或放弃完成权。生产端应由实际掌管外部工作的对象持有至完成或确认取消。

在游戏协程中等待一次信号或派发器通知见[在协程中等待下一次事件](events.md#在协程中等待下一次事件)。

### 在 task 中直接等待第三方请求

链接 `caors::async`，包含 `caors/async/completion.h`。第三方在请求所属命名空间提供
`caors_as_task`，声明在等待表达式前可见。Caors 通过参数相关查找（ADL）调用一次适配函数，
传入当前任务实际所属的 `caors::scope&`。函数必须按值返回 `caors::task<R>`，`R` 可为 `void`。
只有非 const 右值能使用此扩展。普通 awaiter 和只定义了 `operator co_await` 的请求无法接入。

```cpp
namespace example {
using answer = caors::result<caors::async_outcome<payload>, caors::submit_error>;

caors::task<answer> caors_as_task(caors::scope& owner, request input) {
  auto pair = caors::make_unique_completion<payload>(owner);
  if (!pair)
    co_return caors::unexpected{pair.error()};
  input.backend.data = std::move(input.data);
  input.backend.pending.emplace(std::move(pair->first));
  co_return co_await std::move(pair->second).observe();
}
} // namespace example
```

在任务中可写 `co_await example::request{backend}`，具名请求使用 `co_await std::move(req)`。
适配协程按值接收请求，让帧持有移入的状态。不要让惰性协程借用请求形参的右值引用。
作用域只在任务执行期间借用，后端必须独立持有已接纳的请求资源和生产端。
示例设备一次只接纳一个请求，完整代码见[安装消费程序](../../tests/installed_package/components/async.cpp)。

- 外层失败保留登记时的 `submit_error`。启用异常时，登记分配抛出的 `std::bad_alloc` 在撤销登记后沿任务传播。
  禁用异常时，分配失败遵循资源的终止策略。
- 内层失败保留 `operation_failure`，包括取消和无续体许可。领域错误可由 `payload` 自身表达。
  独占载荷须可无异常移动。
- 子任务继承执行器与取消令牌。已完成的操作可同步取值，实际挂起后按等待点的执行器恢复。
  取消观察不会撤回外部工作，关闭作用域会拒绝新登记，已接纳的生产者仍须报告终态。
  单线程 Web 由宿主分轮驱动后端和执行器，轮次之间交还事件循环。

## 持续执行席位与逻辑队列

手动执行器和线程池都可调用 `reserve_driver` 接管无异常回调，返回独占的 `driver_slot`。每轮回调返回 `driver_action::idle`、`again` 或 `stop`。同一席位至多运行一个轮次；`request_schedule()` 合并唤醒，运行期间的唤醒可触发下一轮。空闲席位仍计入排空，宿主应完成业务收尾后调用 `stop()` 或销毁句柄。执行器及回调代码须活过在途轮次。

第三方执行器可用 `continuation_permit::adopt(reservation)` 交付已成功预留的稳定席位。适配对象须提供无异常的 `post(work_item&&)` 和 `release()`，负责一次兑现或归还，并保证关闭后仍能兑现。工厂本身直接借用席位；执行器在接纳前完成资源分配，负责失败回滚。

`create_lane(options)` 返回执行器拥有的稳定指针，可转为 `executor_ref` 或 `driver_executor_ref`。独立关闭 Lane 后仍会执行已接纳工作，关闭宿主则同时关闭所有 Lane。线程池由已有 worker 执行所有 Lane，单线程宿主统一轮询 manual_executor。权重与并发上限须为正值。
