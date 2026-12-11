# SorenderParams：参数系统

SorenderParams 负责**参数的唯一数据源**：参数的类型检查、范围裁剪、变化通知、只读监控、预设保存与加载，以及把参数映射到着色器的 uniform。

它不包含任何界面代码。界面（SorenderUI）只读取参数并通过 `set` 写回，因此同一套参数可以被界面、代码、预设文件共同修改。

头文件位于 `SorenderParams/include/SorenderParams/`：

| 头文件 | 内容 |
|---|---|
| `ParameterSet.h` | 参数集合、参数信息、监控 |
| `Inspect.h` | inspect 约定：把对象的字段注册为参数 |
| `Preset.h` | 预设的捕获、应用、文本格式与文件读写 |
| `ShaderBinding.h` | 参数与着色器 uniform 的映射、增量推送与派生 uniform |

命名空间：`Sorender::params`。

---

## 1. 参数类型与元数据

### 类型

```cpp
enum class ParamType { Float, Int, Bool, Vec2, Vec3, Vec4 };
using ParamValue = std::variant<float, int, bool, glm::vec2, glm::vec3, glm::vec4>;
```

支持的 C++ 类型与参数类型一一对应（`ParamTraits`）：`float`、`int`、`bool`、`glm::vec2/3/4`。其他类型不能注册，会在编译期报错。

### `ParamOptions`：参数的元数据

| 字段 | 默认值 | 说明 |
|---|---|---|
| `description` | 空 | 界面中的提示文字 |
| `min`, `max` | ±∞ | 范围，**作用于向量的每个分量**，写入时裁剪 |
| `step` | 0 | 仅供界面使用的拖动步长，不影响取值 |
| `isColor` | false | 向量参数是否为颜色（界面使用颜色选择器） |

### `ParamInfo`：查询得到的信息

`name`、`description`、`type`、`min`、`max`、`step`、`isColor`，以及 `bound`（是否由外部变量或函数提供数据）。

---

## 2. 参数集合：`ParameterSet`（`ParameterSet.h`）

### 注册参数

```cpp
params::ParameterSet set;

// 1. 由参数集合拥有值
set.add("light.intensity", 1.0f, {.description = "光强", .min = 0.0f, .max = 10.0f});

// 2. 绑定外部变量：读写直接作用于 color
glm::vec4 color{1.0f};
set.bind("material.color", color, {.isColor = true});

// 3. 通过访问器绑定：数据由函数提供（如对象的属性）
float speed = 2.0f;
set.bindAccessor<float>("car.speed",
    [&] { return speed; },
    [&](float v) { speed = v; },
    {.min = 0.0f, .max = 30.0f});
```

| 方式 | 数据所有者 | 生命周期要求 |
|---|---|---|
| `add` | 参数集合 | 无 |
| `bind` | 外部变量 | 外部变量必须比参数集合活得久 |
| `bindAccessor` | 访问器背后的对象 | 对象销毁前调用 `removePrefix` |

- 名称必须唯一，且不能包含空白字符。
- `bind` / `bindAccessor` 注册时会记录当前值作为默认值（用于 `reset`）。

### 读写

```cpp
float v = set.get<float>("light.intensity");   // 类型不一致时抛出 std::invalid_argument
set.set("light.intensity", 20.0f);             // 按 min/max 裁剪后写入：得到 10.0
set.set("material.color", glm::vec4(0.5f));
set.reset("light.intensity");                  // 恢复到注册时的默认值
set.resetAll();
```

- `set` 检查类型，对向量按分量裁剪，**值未改变时不通知监听者**。
- `value(name)` 返回 `ParamValue`（变体），`setValue` 接收变体。

### 查询与管理

| 方法 | 说明 |
|---|---|
| `has(name)` | 是否存在 |
| `info(name)` / `infos()` | 单个或全部参数的信息（`infos` 按名称排序） |
| `removePrefix(prefix)` | 移除以 `prefix` 开头的参数与监控，用于对象销毁前解除绑定 |
| `snapshot()` | 所有参数的当前值（`std::map<std::string, ParamValue>`） |
| `apply(snapshot)` | 把快照写回。未知名称或类型不一致的值被跳过，返回被跳过的名称 |

### 监听者

```cpp
set.addListener([](std::string_view name, const params::ParamValue &value) {
    redraw.request();                         // 参数改变时请求重绘
});
```

监听者在值**真正改变**时被调用，与写入方式无关（代码、界面、预设加载都会触发）。

### 只读监控

监控用于显示只读数值（如帧时间）的历史曲线：

```cpp
set.watch("frame.ms", "帧时间（毫秒）", [] { return lastFrameMs; }, /*historySize=*/240);
// 每帧：
set.sample();                                 // 调用所有采样函数并记录历史
float now = set.monitorValue("frame.ms");
const std::deque<float> &hist = set.history("frame.ms");
auto names = set.monitorNames();
```

- 监控不能写入。
- `sample()` 才会记录历史，历史超过 `historySize` 时丢弃最旧的样本。

---

## 3. inspect 约定（`Inspect.h`）

对象用一个模板方法描述自己的可调字段，**不需要反射**：

```cpp
struct Rect {
    bool visible = true;
    glm::vec2 position{0.0f};
    std::optional<Collider> collider;
    float area = 0.0f;

    template <typename I>
    void inspect(I &in) {
        in.field("visible", visible);
        in.field("position", position, {.step = 0.01f});
        in.nested("transform", transform);          // 嵌套的可检视对象
        in.optional("collider", collider);          // 可选对象，开关为 rect.collider
        in.readonly("area", area);                  // 只读，作为监控记录历史
    }
};

params::inspectInto(set, "rect", rect);   // 注册为 rect.visible、rect.position、...
```

### 字段类型

| 方法 | 作用 |
|---|---|
| `field(name, value, options)` | 可调字段，绑定到 `value` |
| `nested(name, child)` | 嵌套的可检视对象，字段名为 `前缀.名称.子字段` |
| `optional(name, opt)` | 可选对象。开关为 `前缀.名称`（布尔参数）：打开时对象被创建，关闭时被销毁 |
| `readonly(name, value)` | 只读数值，作为监控 |

### 注册与刷新

`inspectInto(set, prefix, object)` 先移除 `prefix.` 下已有的参数，再重新注册。因此对象的结构变化后（例如可选对象的开关改变）再次调用即可刷新。

### 可选对象的存活标记

可选对象关闭后，它的内部字段仍然可能被界面或参数访问，但对象已经被销毁。实现使用共享的存活标记（`shared_ptr<bool>`）：

- 对象关闭时，内部字段读取为默认值，写入被忽略。
- 因此不会访问已销毁的数据。
- 开关改变后需要重新调用 `inspectInto` 才能看到内部字段。

---

## 4. 预设（`Preset.h`）

预设是一组命名的参数值，可以保存为文本并在之后加载。

```cpp
params::Preset p = params::capturePreset(set, "夜景");     // 捕获当前全部参数
auto skipped = params::applyPreset(set, p);                // 应用；返回被跳过的名称

std::string text = params::toText(p);                      // 文本
params::Preset q = params::fromText(text);                 // 解析，格式错误时抛出 std::runtime_error（含行号）
params::saveFile(p, "presets/night.txt");
params::Preset r = params::loadFile("presets/night.txt");
```

### 文本格式

```
name 夜景
light.intensity f 2.5
material.color v4 1 0.5 0 1
debug.enabled b 1
count i 3
```

- 第一行 `name <名称>`。
- 其他行：`<参数名> <类型> <值...>`，类型为 `f`（浮点）、`i`（整数）、`b`（布尔，1/0）、`v2`/`v3`/`v4`（向量）。
- 浮点数使用最短可逆的十进制形式，保存后再加载数值完全一致。

### 应用规则

- 未知参数、类型不一致的值被跳过，并在返回值中列出。
- 应用预设会触发监听者（值改变时）。

### 运行时参数

画布尺寸等运行时参数不应进入预设。示例中的做法是在 `capturePreset` 的结果中删除这些名称（见 `examples/paper`），或在界面层通过过滤器排除（`SorenderUI::PresetPanel` 的 `include` 参数）。

---

## 5. 着色器映射：`ShaderBinding`（`ShaderBinding.h`）

把参数映射到着色器的 uniform，并负责**增量推送**：只有值改变的参数才会写入 GL。

```cpp
auto shader = std::make_shared<Sorender::Shader>(Sorender::Shader::fromSource(vs, fs));
params::ShaderBinding binding(shader, set);

binding.map("light.intensity", "uIntensity");   // 参数名 -> uniform 名
binding.map("material.color");                  // 同名映射
binding.derive("uSizing", {"canvas.width", "canvas.height"},
    [](const Sorender::Shader &s, const params::ParameterSet &p) {
        s.setVec2("uSizing", p.get<float>("canvas.width"), p.get<float>("canvas.height"));
    });

for (auto &issue : binding.issues()) std::cerr << issue << '\n';

// 每帧：
binding.sync();   // 推送变化的参数与派生 uniform，返回写入的数量
```

### 映射状态

| 状态 | 含义 |
|---|---|
| `Active` | uniform 存在且类型与参数一致 |
| `Missing` | uniform 或参数不存在（uniform 可能被着色器优化掉，参数可能已被移除） |
| `Mismatch` | uniform 存在但类型与参数不一致 |

- `map` 时参数不存在，或**类型与 uniform 不一致**，抛出 `std::invalid_argument`。
- uniform 不存在只记录为 `Missing`，不抛出异常。
- `issues()` 列出所有无法推送的映射的说明。
- `state(param)`、`mappingInfos()`、`derivedInfos()` 用于界面显示映射状态。

### 派生 uniform

`derive(uniform, inputs, writer)`：uniform 由若干输入参数计算得出。只在输入参数改变时调用 `writer`。典型用途是把宽高比、组合矩阵等从多个参数计算出来。

### 热重载

着色器程序对象改变（热重载）时，`sync()` 会重新检查全部映射并推送全部参数，不需要手动处理。

### 注意

- 映射的 uniform 应由 `ShaderBinding` 统一管理。直接调用 `Shader` 的 setter 写同一个 uniform，会被下一次 `sync` 覆盖。
- 参数集合必须比 `ShaderBinding` 活得更久。

---

## 6. 典型用法

```cpp
// 初始化
params::ParameterSet parameters;
params::inspectInto(parameters, "paper", look);        // 结构体的字段
parameters.add("canvas.width", 800.0f);
parameters.watch("frame.ms", "帧时间", [&] { return frameMs; });

params::ShaderBinding binding(shader, parameters);
for (auto &m : mappings) binding.map(m.param, m.uniform);

// 变化时请求重绘
parameters.addListener([&](auto, auto) { redraw.request(); });

// 每帧
parameters.sample();
binding.sync();
```

界面层使用 SorenderUI 的 `drawParameters(parameters)` 直接显示与编辑这些参数（见 [SorenderUI.md](SorenderUI.md)）。
