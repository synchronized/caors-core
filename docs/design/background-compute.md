<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 后台计算的结果所有权、帧预算与验收

[后台计算参考](../reference/tasks.md#后台计算)描述已提供的 Native、Web、轮询和协程接口。下文的独占结果和帧预算方案尚未实现。[独立实验](../../tests/experiments/background/CMakeLists.txt)用于对照，不随常规安装包交付。

## 操作声明与返回值

能直接写入目标缓冲区的网格处理沿用 `compute_fn`，返回已写入的字节数。由第三方库自行分配像素的解码操作可选用 `owned_compute_fn`，返回独占存储。两者只在调用期间借用输入，失败都返回应用错误码。

```cpp
namespace bg = caors::background;

caors::result<std::size_t, std::uint32_t>
prepare_mesh(std::span<const std::byte> input, std::span<std::byte> output) noexcept;

caors::result<bg::owned_bytes, std::uint32_t>
decode_rgba8(std::span<const std::byte> input, std::size_t output_limit) noexcept;
```

两类操作共用编号、格式版本、输入上限、输出上限和入口名。生成器按分组选择函数签名，在两组间统一检查编号与版本组合的唯一性。

```cmake
caors_add_compute_module(transforms
  HOST sample
  OPERATIONS 1:1:1048576:2097152:prepare_mesh
  OWNED_OPERATIONS 2:1:4194304:16777224:decode_rgba8
  SOURCES transforms.cpp)
```

`operation` 尾部追加默认空的独占入口和默认预分配的模式字段，保留已有四项初始化。手写独占操作用 `bg::operation::owned({2, 1}, 4194304, 16777224, &decode_rgba8)`。Native 只允许对应入口非空。Web 宿主两个入口都为空，必须显式保留模式。生成清单摘要涵盖分组，拒绝模式不匹配的 Worker。结构布局变化要求一起重建宿主、相关动态库和 Worker。

### 独占结果的交接

`owned_bytes` 只在生产端使用，只能移动。候选构造方式如下，假设解码器已校验尺寸、行跨度和乘法溢出，`header` 为按约定字节序编码的 8 字节宽高。

```cpp
caors::unique_ptr<std::byte> pixels{
    reinterpret_cast<std::byte*>(raw),
    {nullptr, [](void*, void* p) noexcept { stbi_image_free(p); }}};
return bg::owned_bytes::adopt(std::move(pixels), size, capacity, header);
```

- `adopt` 接管指针和释放器，按值复制可选前缀。候选内联上限为 32 字节，足以容纳宽高、行跨度等小型头部，避免为头部再分配内存。用定长字节数组模板在编译期限制长度。更大的头部由操作自行组织为一个连续块。
- `size` 是已初始化长度，`capacity` 是整块占用。禁止借用输入或栈内存。空指针只允许长度和容量均为零。生产者应在分配前按请求的 `limits.output` 检查上限。服务复核 `size <= capacity`、`prefix_size <= output_limit` 和 `capacity <= output_limit - prefix_size`，越界按 `invalid_output` 结算并销毁结果。第三方库内部临时分配计入 `scratch` 预估。
- 操作返回应用错误时由操作清理局部资源，服务保留 `operation_failed` 和应用码。成功交接后由服务负责释放，即使随后取消、校验失败或传输失败。取消不能提前释放运行中的输入和输出。

### 两端如何提供连续视图

提交、轮询和协程等待维持统一接口。`output::view()` 始终按前缀、有效载荷的顺序提供连续只读字节。只有服务能把预算凭据绑定到最终 `output`。

- Native 接纳独占操作时预留输出额度，省去预分配输出块。无前缀时直接接管存储。有前缀时在后台额外预留 `prefix_size + size`，再分配连续块并拼接。释放原块后退还临时额度，原输出额度随最终结果保留。建议新增终态 `compute_errc::budget_exhausted` 和 `compute_errc::out_of_memory` 区分拼接预算不足和分配失败，已接纳请求只完成一次。
- Native 结果可以晚于服务销毁。先释放存储，再归还额度，移动赋值覆盖旧结果时也遵守该顺序。释放器须能在任意线程执行，回调代码、上下文及所属动态库须活到最后一次释放。线程绑定的资源使用预分配入口，在操作内复制并就地释放。
- Web 宿主沿用现有输出缓冲区和传输预算。Worker 在所有者存活期间把前缀和载荷直接写入同一个独立传输缓冲区，避免先在 Wasm 堆拼接。桥接层在正常和异常退出时均释放原块，跨端只发送字节和状态。强制终止 Worker 无法保证执行析构，需显式清理外部资源的操作须先排空。

验收时混用两类操作，对照 Native 与 Web、轮询与协程的字节和错误码。覆盖空结果、容量越界、拼接预算不足、分配失败、过期 Worker、取消与关闭竞争。用计数释放器检查跨线程销毁、移动覆盖和服务销毁后持有结果，核对每块只释放一次且额度最终归还。分别测量无前缀接管、带前缀拼接和 Web 传输的峰值内存。

## 帧预算候选方案

优先保持主线程可响应，再优化复制量和总耗时。单个在途请求限制了并发量，仍无法限制单次 Web 消息复制的成本。若业务回归表明单次推进持续超时，再评估增加 `poll(frame_budget)`。

- 按处理项数和传输字节数限制每轮推进，统计输入发送和输出回拷。提交栈内的立即派发单独计费，应用限制每帧提交量。
- 耗尽额度时保留未处理项，不能让新请求插队。单个超帧结果可以独占一次推进并报告超额，防止永久阻塞。预算只能约束工作量，不能保证帧耗时。
- 测试取消与预算耗尽的交错。关闭排空期间即使普通帧已停止，宿主也要能继续推进，所有已接纳工作只结算一次。
- 若大块回拷仍引起卡顿，再测分块传输带来的额外消息、延迟与跨帧所有权成本。独立 Worker 只[转移独立缓冲区](https://developer.mozilla.org/en-US/docs/Web/API/Web_Workers_API/Transferable_objects)，不转移 Wasm 线性内存。[终止 Worker](https://developer.mozilla.org/en-US/docs/Web/API/Worker/terminate)时不能等待清理回调。

## 业务验收

以[正式安装包消费测试](../../tests/installed_package/background_worker/main.cpp)为起点。独立原型的性能数据不能代替正式组件的业务验收。

- Granit 使用完整 Viewer，对照真实贴图、非方图和损坏输入。检查维度、行跨度与乘法溢出，接收端复核实际长度。用独立回归验证渐进预览、交互及画面一致性。计时组在加载期间关闭画面读回，固定设备、构建和样本，轮换同步、专用 Worker 与正式组件。
- Gneiss 使用真实网格的顶点、索引和布局参数，比对输出字节与模型半径。验证多个规模，确定传输开销何时超过直接计算。是否在宿主直接计算由应用根据负载决定。
- 优先比较主线程长任务次数、累计时长和超过 50 ms 的帧间隔，另记最坏帧间隔、首帧、上传、完整加载耗时与 Wasm 堆容量。区分累计复制量和物理峰值。独立解码分开记录冷启动及至少 30 轮热态，通用桥端到端 p95 相比专用 Worker 的初步开销目标为 10% 以内。完整应用单独报告样本量和波动。
- 两个真实消费者各接入第二个操作，验证无需更改驱动或编写业务 JS。检查受限内存、重复装卸、票号耗尽、取消上传后的所有者保活，以及 [DLL 卸载边界](../concepts/module-boundary.md)。未覆盖的平台与浏览器单独标注。
