<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Events

Events 提供同步订阅、广播和按类型排队的派发器。宿主通过
`update()` 选择派发时机，例如在一帧的状态更新结束后交付通知。

## 设计目标

当前已覆盖：

- `core::delegate<R(Args...)>`：非拥有函数委托，支持自由函数、成员函数和函数对象左值。
- `events::signal<void(Args...)>`：按连接顺序同步广播多个监听者。
- `events::sink<void(Args...)>`：signal 的连接视图，只允许连接、断开和查询，不暴露 `emit()`。
- `events::connection`：手动断开一次 signal 订阅。
- `events::scoped_connection`：析构时自动断开订阅。
- `events::dispatcher`：按事件类型入队，在显式 `update()` 时同步批量派发。
- signal 内部监听者列表使用 CAORS allocator，构造 signal 时可传入 `memory_resource`。
- dispatcher 的事件队列、监听者列表和类型索引使用 CAORS allocator，构造 dispatcher 时可传入
  `memory_resource`。

当前不会包含：

- 跨线程同步。
- 自动持有对象生命周期。
- 后台异步调度、优先级队列或线程切换。

## 命名空间和头文件

通过 CMake 请求组件 `events` 并链接 `caors::events`，即可使用以下接口。

| 类型 | 公共头文件 |
| --- | --- |
| `caors::core::delegate` | `caors/core/delegate.h` |
| `caors::events::signal` | `caors/events/signal.h` |
| `caors::events::sink` | `caors/events/sink.h` |
| `caors::events::connection`、`caors::events::scoped_connection` | `caors/events/connection.h` |
| `caors::events::dispatcher` | `caors/events/dispatcher.h` 或 `caors/events.h` |

## delegate

`delegate<R(Args...)>` 是非拥有函数委托。它只保存一个类型擦除调用入口和一个可选对象指针，不分配内存。

自由函数：

```cpp
int double_value(int value);

caors::core::delegate<int(int)> callback;
callback.connect<&double_value>();

int result = callback(7);
```

成员函数：

```cpp
struct listener {
  void on_value(int value);
};

listener target;
caors::core::delegate<void(int)> callback;
callback.connect<&listener::on_value>(&target);
callback(42);
```

函数对象左值：

```cpp
int total = 0;
auto add = [&](int value) {
  total += value;
};

caors::core::delegate<void(int)> callback;
callback.connect(add);
callback(3);
```

需要注意：

- 绑定成员函数或函数对象时，目标对象必须比 delegate 活得更久。
- 函数对象必须是左值，delegate 不复制、不拥有，也不延长其生命周期。
- 未绑定 delegate 后调用属于调用方错误，调试构建会触发断言。

## signal

`signal<void(Args...)>` 是同步广播信号。第一版只支持 `void` 返回值，因为多个监听者的返回值没有统一语义。

```cpp
caors::events::signal<void(int)> changed;

auto listener = [](int value) {
  // 同步处理事件。
};

caors::events::connection current = changed.connect(listener);
changed.emit(10);
current.disconnect();
```

成员函数也可以直接连接：

```cpp
listener target;
caors::events::connection current =
    changed.connect<&listener::on_value>(&target);
```

`scoped_connection` 用于作用域内自动断开：

```cpp
{
  caors::events::scoped_connection scoped{changed.connect(listener)};
  changed.emit(10);
}

changed.emit(20); // listener 已断开。
```

需要注意：

- signal 按连接顺序同步调用监听者。
- signal 不做线程同步；跨线程连接、断开或 emit 时调用方需要自行加锁。
- `connect(f)` 复制左值、移动右值，保存的回调可以持有只移动的捕获。需要订阅原对象时，用 `core::delegate<void(...)>` 绑定左值再传给 `connect`。成员函数入口同样借用实例，目标须活过订阅。
- `connection` 和 `scoped_connection` 弱引用信号。信号销毁后句柄查询为假，断开返回 false，RAII 析构安全。
- `connection::release()` 和 `scoped_connection::release()` 只释放句柄所有权，不会主动断开订阅。
- emit 期间断开连接会延迟清理；新增的监听者从下一轮广播起可见，包括当前回调发起的嵌套广播。禁止在广播或清理回调期间销毁信号。
- 监听者抛出异常时，本轮后续监听者不会执行。异常向调用方传播，最外层 emit 退出时仍会清理已断开的槽；捕获异常后可以继续连接和广播。
- 大对象参数建议使用 `const T&` 作为 signal 签名，避免多监听者广播时发生不必要拷贝。

## sink

`sink<void(Args...)>` 是 signal 的订阅入口视图。它适合把“允许外部订阅”的能力暴露出去，同时避免外部直接
触发事件：

```cpp
caors::events::signal<void(int)> changed;
caors::events::sink<void(int)> listeners{changed};

auto current = listeners.connect(listener);
changed.emit(10);
```

需要注意：

- sink 不拥有 signal，也不延长 signal 生命周期。
- sink 不提供 `emit()`；事件触发权仍保留在 signal 或 dispatcher 的拥有者手中。
- sink 的线程安全和生命周期约束与底层 signal 相同。

## dispatcher

`dispatcher` 是按事件类型存储的同步事件队列。监听者通过 `sink<Event>()` 订阅 `const Event&`：

```cpp
struct resource_reloaded {
  caors::guid guid;
};

caors::events::dispatcher events;

auto connection = events.sink<resource_reloaded>().connect(on_resource_reloaded);
events.enqueue(resource_reloaded{texture_id});

events.update<resource_reloaded>(); // 派发这一类事件。
```

常用入口：

- `sink<Event>()`：获取指定事件类型的订阅视图。
- `try_enqueue(event)` 返回 `result<void, enqueue_error>`。`try_emplace<Event>(args...)` 在队列里直接构造，成功返回借用指针。队列满或关闭时先返回错误，传入的右值仍归调用方；构造和分配异常原样传播。
- `enqueue(event)` 和 `emplace<Event>(args...)` 适合调用方已保证开放且有余量的场合，后者返回事件引用。两者在拒绝时访问失败结果，启用异常时抛出 `std::bad_variant_access`。
- `trigger<Event>(event)`：立即同步触发事件，不经过队列。
- `update<Event>()`：派发指定事件类型当前已经入队的事件。
- `update()`：按事件类型首次使用顺序派发所有当前已经入队的事件。
- `clear<Event>()` / `clear()`：丢弃未派发事件。

游戏可以在场景创建时设置容量。下面的容量是所有事件类型共享的 128 条；拒绝时，宿主仍可保存 `event` 稍后处理。

```cpp
caors::events::dispatcher scene_events{nullptr, 128};
resource_reloaded event{texture_id};
auto accepted = scene_events.try_enqueue(std::move(event));
// accepted.error() 可在失败分支区分 full 和 closed。
scene_events.close();
scene_events.update(); // 在宿主线程派发已接纳事件。
```

需要注意：

- dispatcher 不是异步调度器；`update()` 在调用线程同步执行监听者。
- 第一版不做跨线程同步；跨线程入队、连接或派发时调用方需要自行加锁。
- `update<Event>()` 派发期间新增的同类事件会留到下一次 `update<Event>()`。
- 全量 `update()` 在第一个监听回调前固定所有类型的批次。类型按首次使用顺序派发，同类按入队顺序派发。回调新投递的事件进入下一次更新；显式嵌套调用 `update()` 或 `update<Event>()` 可以处理这些新事件。需要同步通知时可直接 `trigger()`。
- 队列默认按需增长。构造时传 `dispatcher{resource, capacity}` 可限制整个派发器的待发条数，零容量拒绝所有入队。尚未开始派发的批内事件计入额度，开始派发一个事件即释放一个名额。满载返回 `enqueue_error::full`。
- `close()` 可重复调用，之后入队返回 `enqueue_error::closed`。宿主在调用线程用 `update()` 排空或用 `clear()` 丢弃待发事件；回调内清空也会跳过批内余项，在途载荷活到回调结束。同步 `trigger()` 独立于队列关闭。
- 监听器抛异常时，异常从 `update` 传出。已开始的事件不会重试，同类型的未处理事件仍排在回调新入队的事件前面。
- dispatcher 的订阅入口沿用 signal 的目标所有权规则。
- 事件类型 key 只用于当前进程内队列索引，不是稳定类型 ID，不能用于序列化或跨模块协议。

## 在指定执行器处理事件

链接 `caors::events_execution` 并包含 `caors/integration/events_execution.h`。例如，加载线程可发布一条拥有资源 ID 的通知，游戏线程在下一次轮询时更新场景。只对需要切换线程的订阅调用 `connect_on`。

```cpp
auto connection = caors::integration::connect_on(
    events.sink<resource_reloaded>(), caors::execution::executor_ref{game_thread},
    [&](const resource_reloaded& event) noexcept { scene.mark_dirty(event.guid); },
    [&](caors::execution::submit_error reason, caors::execution::work_item&& work) {
      if (reason == caors::execution::submit_error::full)
        pending.push_back(std::move(work)); // 发布方保存，腾出席位后再投递。
    });
```

发布时，每份此类订阅复制一份事件。副本必须拥有稍后使用的数据；较大的只读载荷可使用 `std::shared_ptr<const T>`。执行器接纳后持有工作项，运行时以 `const Event&` 调用接收函数。多个工作项共享同一个接收函数实例，线程池可能并发调用它；需要串行处理时选择主线程队列或串行执行器。接收函数须为 `noexcept`。复制或分配失败抛出的异常沿同步发布调用栈传播。

拒绝回调在发布线程运行。回调可丢弃工作，也可移动保存，稍后用 `game_thread.try_post(std::move(work))` 重试。这样只补送给这一位监听者。示例中的 `pending` 由发布方管理，队列关闭时示例选择丢弃。宿主在事件源所属线程断开连接，已接纳及保留待重试的工作仍可运行。释放场景、卸载插件前，先停止新投递，再排空已接纳的任务，处理或销毁宿主保留的工作项，确保回调、外部借用和载荷析构所需代码都还有效。[可运行的重试示例](../../tests/installed_package/components/events_execution.cpp)

## 在协程中等待下一次事件

游戏脚本可链接 `caors::events_async`，包含 `caors/integration/events_async.h`，在事件源所属的主线程或串行执行器上等待。例如，场景要在下一次资源重载时刷新一次：

```cpp
caors::async::task<void> refresh_once(caors::events::dispatcher& events, scene& current) {
  auto event = co_await caors::integration::await_event(events.sink<resource_reloaded>());
  current.refresh(event->guid);
}
```

等待任务开始执行时才安装订阅。第一次通知先断开订阅，再复制载荷；重复发布和复制期间的嵌套发布都只产生一次结果。`std::shared_ptr<const Event>` 持有副本，允许原事件先销毁。载荷内引用的数据需自行保活，运行时的内存资源须活过共享结果。

订阅、发布和协程恢复在同一串行执行域内进行。事件源须活到订阅安装完毕，此后销毁事件源或清除该订阅会唤醒等待者。其他线程可以请求取消；宿主继续驱动原执行器，直到任务结束并释放订阅。已交付的结果在恢复前仍有效。等待已撤回时，稍后发布的事件不会再恢复任务。

等待占用根作用域一个外部操作名额，挂起时需要一个续体席位。启用异常的构建中，等待被取消时报告 `async::operation_cancelled`，额度不足时报告 `std::runtime_error`，复制事件失败时由等待者观察原异常。禁用异常时，取消和额度失败沿用 Async 的终止契约。[安装消费示例](../../tests/installed_package/components/events_async.cpp)

## 跨插件共享事件

宿主和插件使用同一份 Runtime、兼容的 C++ ABI 及公共头中的事件定义。宿主可在加载需要该事件的插件时按需声明队列，把返回值和派发器传给插件。重复声明复用同一队列。

```cpp
// 宿主在进入插件之前执行。
auto damage = events.declare_event<damage_event>();

// 插件初始化时执行。binding_ 和 listener_ 是本次插件实例的成员。
auto binding = events.bind_event(damage);
if (!binding)
  return false;
binding_.emplace(std::move(*binding)); // std::optional<dispatcher::event_binding>
listener_.reset(events.sink<damage_event>().connect(on_damage)); // events::scoped_connection
```

绑定成功后，插件照常用 `events.try_enqueue(damage_event{...})` 投递，宿主用 `events.update()` 派发。所有参与者共用宿主的队列容量、关闭状态和批次。将声明用于另一派发器会得到 `wrong_dispatcher`；插件若已在宿主派发器中创建自己的同类型队列，绑定返回 `type_already_used`，两个队列及其中载荷都保留。这时仅清空载荷仍会留下由插件创建的队列；须在卸载该插件前销毁误用的派发器。插件应先完成绑定，再开放投递和订阅。私有事件使用插件自己的派发器。

卸载由宿主在所有相关回调都已退出时协调：停止插件产生事件，排空或清掉依赖插件代码或数据的载荷，断开插件监听，销毁插件私有派发器并释放绑定，然后卸载动态库。宿主派发器必须活过所有绑定。重载的插件重新绑定并订阅；宿主队列和其余插件继续工作。[双插件卸载重载用例](../../tests/events/shared_dispatcher/host.cpp)

## 应用事件

宿主可用 signal 或 dispatcher 表达自身业务事件；底座不提供资源重载或资产依赖策略。
事件监听与对象生命周期由宿主约束。

同步订阅测试位于 `tests/events/signal/`，派发器测试位于 `tests/events/dispatcher/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
