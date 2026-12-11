# SorenderUI：控制面板库

SorenderUI 提供**独立的控制面板窗口**，以及一组用于显示与编辑参数、对象、着色器信息的组件。它基于 ImGui 的 Docking 分支与多视口：面板可以停靠在宿主窗口中，也可以拖出成为系统中独立的窗口。

它只负责**显示与反馈**：参数的值由 SorenderParams 保存，对象由 SorenderObject 保存，渲染由 Sorender 完成。SorenderUI 通过读取与写回这些数据工作，不持有业务状态。

命名空间：`SorenderUI`。头文件位于 `SorenderUI/include/SorenderUI/`：

| 头文件 | 内容 |
|---|---|
| `UIWindow.h` | 控制面板窗口：创建、面板注册、事件、绘制、显示切换 |
| `Widgets.h` | 面板组件：参数、监控、着色器信息、映射状态、预设 |

依赖：SorenderParams（参数）、Sorender（`Shader`）、vendor 中的 ImGui（docking 分支，1.93.1）。

---

## 1. 控制面板窗口：`UIWindow`（`UIWindow.h`）

### 基本用法

```cpp
Sorender::SDLOpenGLWindow window;
window.initialize("渲染", 900, 600);           // 先创建渲染窗口，它的上下文必须是当前上下文

SorenderUI::UIWindow ui;
if (!ui.initialize("控制面板", 420, 720)) {    // 创建面板窗口（渲染窗口的上下文必须是当前的）
    std::cerr << ui.getError();
}
ui.addPanel("参数", [&] { SorenderUI::drawParameters(parameters); });
ui.addPanel("监控", [&] { SorenderUI::drawMonitors(parameters); });

while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ui.processEvent(event);                // 每个事件都要传给面板
        window.processEvent(event);
        // 场景相关的事件...
    }
    // 绘制场景...
    ui.render();                               // 绘制面板；返回前恢复渲染窗口的上下文
    window.swapBuffers();
}
```

### 接口

| 方法 | 说明 |
|---|---|
| `bool initialize(title, width, height)` | 创建宿主窗口与 ImGui 上下文。调用前渲染窗口的上下文必须是当前上下文，返回前会恢复它 |
| `const std::string &getError() const` | 初始化失败的原因 |
| `void setFont(fontFile, size)` | 设置字体（必须在 `initialize` 之前调用） |
| `void setPosition(x, y)` | 移动宿主窗口 |
| `void addPanel(title, draw)` | 添加面板。`draw` 每帧调用，只需要绘制内容；`ImGui::Begin/End` 由面板完成 |
| `void processEvent(const SDL_Event &)` | 处理事件：转发给 ImGui；处理切换键；关闭宿主窗口时只隐藏 |
| `void render()` | 绘制一帧：切换到宿主上下文绘制、交换缓冲区，然后恢复渲染窗口的上下文。隐藏时仍推进 ImGui 的空帧 |
| `show()` / `hide()` / `toggle()` / `visible()` | 显示切换 |
| `setToggleKey(key)` / `toggleKey()` | 切换键，默认 `/`（`SDLK_SLASH`） |
| `beginToggleKeyCapture()` / `capturingToggleKey()` | 进入“按下新键绑定”状态；下一次按下的键成为切换键，`Esc` 取消 |
| `wantsTextInput()` | 面板正在输入文本时为真，此时切换键不生效 |
| `windowID()` | 宿主窗口的 SDL ID，用于区分事件来源 |

### 显示切换

- 切换键在**任何窗口**按下都会生效（事件由 `processEvent` 统一处理）。
- 内置的“界面”面板包含“隐藏面板”按钮与“设置切换键”按钮。
- 关闭宿主窗口只会隐藏它，不会退出程序。
- 隐藏时仍然推进 ImGui 的帧。浮出的面板窗口会被 ImGui 回收（ImGui 在次要视口长时间不活跃时销毁它），所以不会残留。

### 实现要点

- **单个 ImGui 上下文**：使用 Docking 与多视口（`ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_ViewportsEnable`）。面板拖出宿主后，由 ImGui 的平台后端创建 SDL 窗口。
- **共享 GL 对象**：宿主上下文在创建时开启 `SDL_GL_SHARE_WITH_CURRENT_CONTEXT`，与渲染窗口共享纹理、着色器程序等对象，因此面板可以读取着色器的 uniform 与属性。
- **垂直同步**：宿主不等待垂直同步（`SwapInterval(0)`），帧率由渲染窗口控制。否则两次等待会使帧率减半。
- **字体**：默认使用 Windows 的微软雅黑（`C:/Windows/Fonts/msyh.ttc`，18 像素），加载中文字符集（简体常用字）。找不到字体时使用 ImGui 默认字体（中文会显示为问号）。

### 与按需重绘配合

面板的交互会产生 ImGui 事件，所以事件循环中把所有事件传给 `processEvent` 即可。应用程序应在参数改动时请求重绘（见 SorenderParams 的 `addListener`）。`render()` 只在重绘时调用。

### 注意

- 上下文切换只发生在 `initialize` 与 `render` 中。其他时候调用 GL 的代码仍在渲染窗口的上下文中。
- `UIWindow` 不可复制或移动（内部保存 ImGui 上下文指针）。
- 析构时销毁 ImGui 上下文、宿主窗口与上下文。

---

## 2. 面板组件（`Widgets.h`）

每个函数都在当前的 ImGui 窗口中绘制内容，可以放在 `addPanel` 的回调里，也可以在自己的窗口中使用。

### `drawParameters(ParameterSet &set)`

显示全部可编辑的参数：

- 按名称中第一个 `.` 之前的前缀分组，每组一个可折叠的标题（默认展开）。
- 控件类型：
  - 浮点：有范围时使用滑条，否则使用拖动条。
  - 整数：有范围时使用整数滑条，否则使用整数拖动条。
  - 布尔：复选框。
  - 向量：拖动条（`DragFloat2/3/4`）；`isColor` 时使用颜色选择器（`ColorEdit3/4`）。
- 每组顶部有“恢复默认”按钮，把组内参数恢复到注册时的默认值。
- 鼠标悬停时显示参数的 `description`。
- 精确输入：按住 Ctrl 单击滑条或拖动条（拖动条也可以双击），进入文本输入模式，输入数值后回车。超出范围的值由参数集合裁剪。

修改通过 `set.set(...)` 写回，因此参数的监听者会收到通知。

### `drawMonitors(const ParameterSet &set)`

显示所有监控的当前值与历史曲线（`PlotLines`）。监控需要应用程序每帧调用 `set.sample()`。

### `drawShaderInfo(const Shader &shader)`

分区域显示着色器信息：

- **Uniform**：名称、类型（如 `vec4`、`sampler2D`）、数组大小、位置。
- **属性**：顶点属性的名称、类型、位置。
- **源文件**：来源说明（`sourceOrigin`）与文件列表（含 `#include` 依赖）。两者都没有时提示“从字符串编译”。
- **宏定义**：构造时传入的 `defines`。

### `drawBindings(const ShaderBinding &binding)`

显示参数与 uniform 的映射状态（正常、缺失、类型不一致），以及派生 uniform 与它的输入参数。

### `PresetPanel`

预设的保存、应用、删除与文件读写：

```cpp
SorenderUI::PresetPanel presets("preset.txt",
    [](const std::string &name) { return name.rfind("canvas.", 0) != 0; });  // 过滤运行时参数
presets.add(params::capturePreset(parameters, "默认"));
ui.addPanel("预设", [&] { presets.draw(parameters); });
```

| 功能 | 说明 |
|---|---|
| 名称输入 + “保存当前设置” | 捕获当前参数（经过过滤器）为新预设，并选中它 |
| 预设下拉列表 + “应用” | 把选中的预设写回参数集合，状态栏显示被跳过的参数数量 |
| “删除” | 删除选中的预设 |
| 文件路径 + “写入文件” / “读取文件” | 按 SorenderParams 的预设文本格式保存或读取 |

- `include` 过滤器决定哪些参数进入预设（捕获与应用都经过它）。
- 读取文件后的预设加入列表并被选中。
- 错误（格式错误、文件无法读写）显示在状态栏。

### 组件之间的关系

```
ParameterSet ──► drawParameters / drawMonitors / PresetPanel
ShaderBinding ─► drawBindings
Shader ────────► drawShaderInfo
```

组件只读取和写回数据，不保存业务状态。`PresetPanel` 是例外：它保存预设列表与界面输入状态。

---

## 3. 示例中的完整用法

参考 `examples/shape/main.cpp` 与 `examples/paper/main.cpp`：

```cpp
ui.addPanel("参数", [&] { SorenderUI::drawParameters(parameters); });
ui.addPanel("视图", [&] {
    if (ImGui::Checkbox("显示碰撞箱", &options.showCollisionBoxes)) redraw.request();
    // 普通的 ImGui 控件，修改后请求重绘
});
ui.addPanel("图形", [&] {
    // 列表与详情：直接读写 SorenderObject 的对象
});
ui.addPanel("着色器", [&] {
    SorenderUI::drawShaderInfo(*shader);
    SorenderUI::drawBindings(binding);
});
```

---

## 4. 限制

- 字体路径是 Windows 固定路径，其他平台需要通过 `setFont` 指定。
- 宿主上下文与渲染窗口共享 GL 对象，`initialize` 沿用渲染窗口的上下文版本设置（4.3 或回退的 3.3）。
- 面板的布局（停靠位置、浮出窗口的位置）由 ImGui 写入工作目录下的 `imgui.ini`。
- 向量参数没有单独的数值输入框，可以使用 Ctrl+单击。
