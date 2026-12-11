# Sorender：OpenGL 渲染核心

Sorender 是对 OpenGL 4.3（不可用时回退到 3.3）与 SDL3 的薄封装。它的设计目标是：

- **RAII 管理资源**：纹理、缓冲、着色器、帧缓冲等都是移动语义的对象，析构时自动释放。
- **不隐藏 OpenGL**：封装尽量保持 GL 的概念（绑定、目标、uniform），方便理解与调试。
- **状态不泄漏**：会改变绑定状态的操作都会恢复调用前的绑定。
- **错误不静默**：编译失败、uniform 类型不一致、GL 错误都会抛出异常或给出日志。

头文件位于 `Sorender/include/Sorender/`，包含方式如 `#include "core/Shader.h"`。

## 目录与模块

| 目录 | 内容 |
|---|---|
| `core/` | 窗口、着色器、纹理、采样器、缓冲、GL 对象、图片、文件、顶点布局、`RedrawScheduler` |
| `render/` | 全屏绘制、网格渲染器、网格、渲染目标、后处理、渲染状态、ShaderSizing |
| `diagnostics/` | GL 错误检查与调试输出 |
| `event/` | 窗口命中测试回调（目前未启用） |

---

## 1. 窗口：`SDLOpenGLWindow`（`core/SDLOpenGLWindow.h`）

封装 SDL 窗口与 OpenGL 上下文，并用 glad 加载函数指针。

### 接口

```cpp
Sorender::SDLOpenGLWindow window;
if (!window.initialize("标题", 800, 600)) {
    std::cerr << window.getError();
}

while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (window.processEvent(event)) continue;   // 本窗口的尺寸变化事件
        // 其他事件...
    }
    // 绘制，使用 window.framebufferWidth() / framebufferHeight()
    window.swapBuffers();
}
```

| 方法 | 说明 |
|---|---|
| `bool initialize(title, width, height)` | 创建窗口与上下文，成功后上下文为当前上下文，glad 已加载 |
| `void swapBuffers() const` | 交换前后缓冲（垂直同步默认开启） |
| `bool processEvent(const SDL_Event&)` | 处理本窗口的像素尺寸变化：更新 viewport 并调用尺寸回调；返回 `true` 表示事件属于本窗口 |
| `void setResizeCallback(fn)` | 尺寸变化回调 `fn(width, height)`，用于重建依赖尺寸的资源（如 `RenderTarget::resize`） |
| `framebufferWidth()` / `framebufferHeight()` | 帧缓冲的**像素**尺寸（高 DPI 下可能大于窗口尺寸） |
| `contextMajor()` / `contextMinor()` / `supportsVersion(major, minor)` | 实际创建的上下文版本 |
| `getWindow()` / `getContext()` | 底层 SDL 句柄，供 ImGui 等库使用 |
| `getError()` | 最近一次错误的文本 |
| `cleanup()` | 手动释放（析构时自动调用） |

### 实现要点

- 依次请求 4.3 core，失败则请求 3.3 core；GLSL 版本由着色器源码决定，与上下文版本无关。
- 只有第一个初始化 SDL 的对象会在析构时调用 `SDL_Quit`，其他对象只释放自己的视频子系统引用。
- 尺寸变化时用 `glViewport` 更新视口；窗口最小化（尺寸为 0）时保留原视口，不调用回调。

### 注意

- 移动语义可用（`std::move`），复制被禁止。

---

## 2. 着色器：`Shader`（`core/Shader.h`）

### 创建

```cpp
// 从文件创建，defines 会插入到 #version 之后
Sorender::Shader shader("shaders/a.vert", "shaders/a.frag", {"USE_FOG", "LEVEL 2"});

// 从内存创建（不支持热重载）
auto s = Sorender::Shader::fromSource(vertexSrc, fragmentSrc, "来源说明（仅用于显示）");
```

- 文件型着色器支持 `#include "..."`（相对于包含它的文件解析，同一文件只展开一次）和 `#define`。
- 编译或链接失败时抛出 `std::runtime_error`，日志中的位置已映射为源文件名与行号。
- 内存型着色器没有文件，不支持热重载，`sourceOrigin()` 返回调用方给出的说明。

### 热重载

```cpp
if (shader.isOutdated()) {        // 源文件或任意 #include 文件被修改
    if (!shader.reload()) {       // 失败时保留原程序
        std::cerr << shader.lastError();
    }
}
shader.reloadIfOutdated();        // 等价的合并写法
```

重载后程序对象改变，`getShaderID()` 返回新值，**uniform 需要重新设置**。配合 `SorenderParams::ShaderBinding` 使用时会自动重新推送。

### 使用与查询

| 方法 | 说明 |
|---|---|
| `useShader()` | 绑定为当前程序 |
| `getShaderID()` / `isLinked()` | 程序对象名与链接状态 |
| `hasUniform(name)` | 通过 GL 查询 uniform 是否存在（被优化掉则为 `false`） |
| `uniformType(name)` | 内省列表中 uniform 的 GL 类型，未知时为空 |
| `activeUniforms()` / `activeAttributes()` | 每次调用重新查询 GL，返回名称、类型、大小、位置 |
| `sourceFiles()` / `defines()` / `sourceOrigin()` | 源文件（含 include）、宏定义、来源说明 |
| `lastError()` | 最近一次重载失败的信息 |

### 设置 uniform

```cpp
shader.useShader();                          // 推荐先绑定
shader.setFloat("uTime", t);
shader.setVec2("uResolution", w, h);
shader.setVec4("uColor", glm::vec4(1.0f));
shader.setMat4("uModel", model);
shader.setIntArray("uIds", ids);             // 数组：长度超过 uniform 时抛出 out_of_range
shader.setVec2Array("uPoints", points);
shader.setSampler("uTex", 0);                // 纹理单元，常由 TextureBinder 设置
```

- 支持 `int`、`bool`、`float`、`vec2/3/4`、`mat2/3/4`，以及对应的数组形式。
- 名称不存在或已被优化掉的 uniform 会被忽略（与 GL 行为一致）。
- 类型不一致（例如对 `float` uniform 调用 `setVec2`）抛出 `std::invalid_argument`。
- GL 4.1 及以上使用 `glProgramUniform*` 直接写入；更低版本临时绑定程序并恢复原状态。

### Uniform Block

`UniformBlock<T>`（`core/UniformBlock.h`）把 C++ 结构体映射到 `std140` 布局的 UBO：

```cpp
struct Camera {                       // 必须是标准布局、可平凡复制、大小为 16 的倍数
    alignas(16) glm::mat4 view;
    alignas(16) glm::vec4 eye;
};
Sorender::UniformBlock<Camera> camera(0);   // binding point 0
camera.attach(shader, "Camera");            // 把着色器中的 uniform block 连接到 binding point
camera.set(Camera{...});
```

`attach` 的可选参数 `members` 可以用 `offsetof` 校验 C++ 与 GLSL 的偏移是否一致。

---

## 3. 纹理与采样

### 纹理对象

| 类 | 目标 | 上传 |
|---|---|---|
| `Texture2D` | `GL_TEXTURE_2D` | `upload(io::Image, srgb)`；`allocate(w, h, internal, format, type)` 仅分配存储（用于渲染目标） |
| `Texture3D` | `GL_TEXTURE_3D` | `upload(w, h, d, channels, voxels, srgb)`，x 最快变化 |
| `TextureCube` | `GL_TEXTURE_CUBE_MAP` | `upload(std::array<Image,6>, srgb)`，面顺序为 +X、-X、+Y、-Y、+Z、-Z |

- 所有纹理继承 `TextureObject<Target>`，提供 `id()`、`bind()`、`generateMipmap()`。
- 默认使用线性过滤，不生成 mipmap。
- `imageFormats(channels, srgb, internal, format)` 把通道数映射为 GL 格式（1 为 R，3 为 RGB，4 为 RGBA）。

```cpp
auto image = Sorender::io::loadImage("assets/flowers.png", 4, true);  // 4 通道，纵向翻转
Sorender::Texture2D tex;
tex.upload(image, /*srgb=*/true);
```

### 采样器：`Sampler`（`core/Sampler.h`）

采样参数与纹理分离，同一个纹理可以配合不同的采样器。

```cpp
Sorender::Sampler clamp;
clamp.setWrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
clamp.setFilter(GL_LINEAR, GL_LINEAR);
clamp.setBorderColor(glm::vec4(0.0f));       // 仅 GL_CLAMP_TO_BORDER 使用
clamp.bindToUnit(1);                          // 直接绑定到单元
Sorender::Sampler::unbindUnit(1);
```

默认值：线性过滤、`GL_REPEAT` 环绕。

### 纹理绑定器：`TextureBinder`（`core/TextureBinder.h`）

记录 "sampler uniform → 纹理 (+采样器)" 的映射，`apply()` 时自动分配纹理单元。

```cpp
Sorender::TextureBinder binder;
binder.set("u_image", picture.id(), &clamp);      // 采样器可以为 nullptr（使用纹理自身参数）
binder.set("u_noise", noise.id(), &repeat);
binder.apply(shader);     // 分配单元并设置 sampler uniform
quad.draw();
binder.unbind();          // 恢复纹理单元状态
```

- 同名 uniform 再次 `set` 会覆盖之前的记录。
- `maxUnits()` 返回硬件支持的纹理单元数。

---

## 4. 缓冲与 GL 对象

### 缓冲：`Buffer`（`core/GLBuffer.h`）

`BufferTarget`：`Array`（VBO）、`ElementArray`（EBO）、`Uniform`（UBO）、`ShaderStorage`（SSBO）。

```cpp
Sorender::Buffer vbo(Sorender::BufferTarget::Array);
vbo.upload(std::span<const Vertex>(vertices));          // 重新分配并上传
vbo.update(0, std::span<const Vertex>(changed));        // 改写已有存储的部分数据
vbo.bindBase(0);                                        // UBO/SSBO 绑定到索引
```

- `upload` / `update` 会自动恢复调用前的绑定（`BufferBindingGuard`）。
- `update` 超出缓冲大小时抛出异常。

### 通用 GL 对象：`GLObject<Traits>`（`core/GLObjectsBetter.h`）

- `Renderbuffer`：`storage(width, height, internalFormat)`。
- `Framebuffer`：`attachTexture(attachment, texture)`、`attachRenderbuffer(...)`、`isComplete()`。
- `VertexArray`：见下一节。
- `FramebufferBindingGuard` / `VertexArrayBindingGuard`：临时绑定并在作用域结束时恢复。

### 顶点布局：`VertexLayout<Vertex>`（`core/VertexLayout.h`）

用成员指针描述顶点结构体，偏移与步长由编译器计算，避免手写 `offsetof`：

```cpp
struct Vertex { glm::vec2 position; glm::vec4 color; int tag; };
Sorender::VertexLayout<Vertex> layout;
layout.attribute<&Vertex::position>(0)     // shader 中 location 0
      .attribute<&Vertex::color>(1)
      .attribute<&Vertex::tag>(2);         // int 使用整数属性
layout.stride();                           // sizeof(Vertex)
layout.attributes();                       // 每个属性的 location、类型、偏移
```

支持的字段类型：`float`、`glm::vec2/3/4`、`int`、`glm::ivec2/3/4`。

### 网格：`render::Mesh`（`render/Mesh.h`）

把顶点缓冲、可选索引缓冲与 VAO 打包在一起：

```cpp
Sorender::render::Mesh mesh(layout, std::span<const Vertex>(vertices),
                            std::span<const std::uint32_t>(indices));   // indices 可省略
shader.useShader();
mesh.draw(GL_TRIANGLES);
```

- 没有索引时使用 `glDrawArrays`，有索引时使用 `glDrawElements`。
- 资源不可复制，可以移动；移动后原对象失效。

### VAO 的两种实现

`VertexArray::setAttributeFormat` 与 `bindVertexBuffer` 在 GL 4.3 下使用新的属性格式 API（`glVertexAttribFormat` + `glBindVertexBuffer`）；在 3.3 下退回到 `glVertexAttribPointer`。调用方不需要区分版本。

---

## 5. 渲染目标与后处理（`render/`）

### 渲染目标：`RenderTarget`（`render/RenderTarget.h`）

```cpp
Sorender::render::RenderTarget target(800, 600, /*withDepth=*/true);
target.bind();                    // 绑定为帧缓冲，视口设为目标尺寸
// 绘制到 target...
Sorender::render::RenderTarget::unbind();   // 恢复默认帧缓冲（窗口），视口需要自己设置
target.colorTexture();            // 颜色纹理，可以作为下一步的输入
```

- 颜色格式为 RGBA8，深度可选 24 位。
- `resize(w, h)` 会重建附件，**之前的内容丢失**。窗口尺寸变化时通常在 `setResizeCallback` 中调用。

### 后处理：`PostProcessPass`（`render/PostProcessPass.h`）

把一张纹理经过一个片段着色器写入当前帧缓冲：

```cpp
Sorender::render::PostProcessPass blur(fragmentSource);   // 片段着色器需要 in vec2 vUV、uniform sampler2D uInput
target.bind();
blur.draw(scene.colorTexture(), clampSampler);
```

- 顶点着色器由 `FullscreenQuad::vertexSource()` 提供，片段着色器不需要自己写顶点部分。
- 也可以传入已有的 `shared_ptr<Shader>`（例如来自 `ShaderCache`）。

### 全屏绘制：`FullscreenQuad`（`render/FullscreenQuad.h`）

```cpp
Sorender::render::FullscreenQuad quad;
// 顶点着色器：
std::string_view vs = Sorender::render::FullscreenQuad::vertexSource();
quad.draw();   // 使用 gl_VertexID 生成覆盖全屏的三角形，不需要顶点数据
```

### 渲染状态缓存：`RenderStateCache`（`render/RenderState.h`）

只在状态真正变化时调用 GL，减少驱动开销：

```cpp
Sorender::render::RenderStateCache cache;
Sorender::render::RenderState state;
state.blend = true;
state.blendSrc = GL_SRC_ALPHA;
state.blendDst = GL_ONE_MINUS_SRC_ALPHA;
cache.apply(state);        // 只推送与缓存不同的字段
cache.invalidate();        // 外部代码修改了 GL 状态后调用
cache.callCount();         // 调用次数（用于性能统计）
```

第一次 `apply` 会从 GL 读取当前状态作为基准。

### 屏幕适配：`ShaderSizing`（`render/ShaderSizing.h`）

把内容（图片）放入窗口的变换，计算结果是一个 `mat3`，由着色器使用：

```cpp
Sorender::render::ShaderSizing sizing;
sizing.fit = Sorender::render::ShaderFit::Contain;   // None / Contain / Cover
sizing.scale = 1.2f;
sizing.rotation = 15.0f;                              // 度
sizing.offsetX = 0.1f;
sizing.apply(shader, "uSizing", canvasW, canvasH, imageAspect);
```

- `None`：按参考尺寸（`worldWidth/worldHeight`，为 0 时使用画布）放置。
- `Contain`：完整放入画布（可能留边）。
- `Cover`：铺满画布（裁剪超出部分）。
- 结果在顶点着色器中用 `uSizing * vec3(uv, 1.0)` 变换坐标。

---

## 6. 2D 网格渲染器：`GridRenderer`（`render/GridRenderer.h`）

把背景网格、坐标轴、标记、矩形、玩家、碰撞箱、预览与光标高亮绘制到整个窗口。调用方使用**网格坐标（格）**描述场景，渲染器负责缩放、平移与像素换算。

```cpp
Sorender::render::GridRenderer renderer;
std::string error;
if (!renderer.initialize(&error)) { /* ... */ }

// 外观参数：style() 可以直接注册为 SorenderParams 参数
Sorender::params::inspectInto(parameters, "grid", renderer.style());

Sorender::render::GridScene scene;
scene.markers = {{0, 0}, {2, 1}};                         // 点标记（网格交点）
scene.cellMarks = {{1, 1}};                               // 网格标记（格子索引）
scene.rects.push_back({glm::vec2(1, 1), glm::vec2(3, 2), /*group=*/-1,
                       Sorender::render::RectRole::Box});
scene.rects.push_back({glm::vec2(-2, -1), glm::vec2(-1, 0), -1,
                       Sorender::render::RectRole::Player});
scene.selected = 0;                                       // 选中的矩形索引
scene.cursor = glm::vec2(0.5f, 0.5f);                     // 高亮光标所在格子

Sorender::render::GridView view{windowSize, pan, zoom};   // 像素尺寸、平移（像素）、缩放
renderer.draw(view, scene);                               // 覆盖整个窗口，不需要先清屏
```

### 绘制内容与规则

- **背景网格**：单格宽高为 `style().cellWidth/cellHeight × zoom`，线宽 `lineWidth`。
- **坐标轴**：x=0、y=0 两条线，颜色 `axis`。
- **网格标记**（`cellMarks`）：整格填充，颜色 `cellMark`。
- **矩形**（`rects`）：填充 `rectFill`，边框 `rectLine`；玩家使用 `playerFill/playerLine`；选中矩形使用 `rectSelect` 的粗边框。
- **合并组**：同一 `group` 的矩形之间的公共边界不绘制，只保留组的外边框。
- **碰撞箱**（`collisionBoxes`）：只画轮廓，颜色 `collisionColor`。
- **预览**（`preview`）：正在拖动绘制的矩形，使用普通矩形颜色。
- **光标高亮**（`cursor`）：整格覆盖，颜色 `cellHighlight`。
- **点标记**（`markers`）：小圆点，颜色 `marker`。

超过上限的数量会被截断：点标记 64、网格标记 128、矩形 64、碰撞箱 64（常量 `GridRenderer::kMax*`）。

### `GridStyle`

| 字段 | 说明 |
|---|---|
| `cellWidth`, `cellHeight` | 单格宽高（像素，未缩放），范围 5–400 |
| `lineWidth` | 网格线宽（像素） |
| `background`, `line`, `axis` | 背景、网格线、坐标轴颜色 |
| `cellHighlight`, `marker`, `cellMark` | 高亮、点标记、网格标记颜色 |
| `rectFill`, `rectLine`, `rectSelect` | 矩形填充、边框、选中边框 |
| `playerFill`, `playerLine` | 玩家颜色 |
| `collisionColor` | 碰撞箱颜色 |

`GridStyle::inspect()` 使用 SorenderParams 的字段约定，因此 `GridRenderer` 本身不依赖 SorenderParams。

### 实现要点

- 全部绘制在一个片段着色器中完成，顶点着色器来自 `FullscreenQuad::vertexSource()`。
- 每次 `draw` 把 `GridStyle` 与场景数据写入 uniform。uniform 数组的上限与着色器声明一致。
- 线条抗锯齿：距离线中心超过 `线宽/2` 后，在 1 像素内过渡。

---

## 7. 图片、文件与路径（`core/Image.h`、`core/file_utils.h`）

```cpp
Sorender::io::Image img = Sorender::io::loadImage("a.png", /*requestedChannels=*/4, /*flip=*/true);
img.width; img.height; img.channels; img.pixels;   // 8 位，行优先
std::string text = Sorender::io::readTextFile("shader.glsl");
std::filesystem::path base = Sorender::io::getBasePath();
auto p = Sorender::io::resolvePath("assets", "textures", "a.png");   // base / 各段
```

- `loadImage` 使用 stb_image。`requestedChannels` 为 0 时保留原通道数；`flipVertically` 为真时把第一行变为图像底部，与 OpenGL 原点一致。失败时抛出 `std::runtime_error`。
- `resolvePath` 以可执行文件所在目录为基准拼接路径。

---

## 8. 调试与诊断（`diagnostics/GLDiagnostics.h`）

```cpp
Sorender::diagnostics::checkError();      // 有 GL 错误时抛出 std::runtime_error，信息包含调用位置
Sorender::diagnostics::setDebugCallback([](auto severity, std::string_view msg) {
    std::cerr << msg << '\n';
});
bool ok = Sorender::diagnostics::enableDebugOutput(/*synchronous=*/true);  // KHR_debug / GL 4.3
```

- `checkError` 使用 `std::source_location`，错误信息包含调用的文件与行号。
- `glGetError` 每次只返回一个错误，所以 `checkError` 应该在每一帧的关键位置调用，而不是只调用一次。
- 调试输出需要驱动支持；不支持时 `enableDebugOutput` 返回 `false`。`synchronous` 为真时错误在调用处触发，方便断点调试。
- 默认的调试回调输出到 SDL 日志。

---

## 9. 帧调度：`RedrawScheduler`（`core/RedrawScheduler.h`）

空闲时阻塞等待事件，只有事件或改动请求时才绘制。

```cpp
Sorender::RedrawScheduler redraw;
redraw.request();                                    // 启动时绘制一次
parameters.addListener([&](auto, auto) { redraw.request(); });   // 参数改动请求绘制

while (running) {
    const bool draw = redraw.pump([&](const SDL_Event &e) {
        redraw.request();                            // 每个事件都会请求绘制（包括动画需要的帧数）
        if (e.type == SDL_EVENT_QUIT) running = false;
        window.processEvent(e);
    });                                              // 空闲时阻塞；有待绘制的帧时不阻塞
    if (!draw) continue;
    draw();
    redraw.frameDone();
}
```

- `request(frames = 2)`：请求接下来至少 `frames` 帧的绘制。多次请求取较大值，不会累加。额外的帧让界面的悬停、布局等动画稳定。
- `pump(handler, timeoutMs)`：有待绘制的帧时只取已到达的事件；否则阻塞直到收到事件或超时（`-1` 表示无限等待）。返回是否应该绘制。
- `frameDone()`：每完成一帧调用一次。
- 需要持续动画（如物体下落、按键移动）时，在每帧的逻辑中调用 `request()`，直到动画停止。

---

## 10. 窗口命中测试（`event/mouse_event.h`）

`HitTestCallback` 为无边框窗口提供边缘调整大小的命中测试（边缘宽度 `resizeBorder = 8` 像素）。它需要通过 `SDL_SetWindowHitTest` 注册，**目前仓库中没有启用**。

---

## 测试与示例

- `test/` 下的测试覆盖着色器、纹理、缓冲、渲染目标、状态缓存等模块，以及 `GridRenderer` 的像素结果（通过读取像素比较颜色）。具体编号以 `test/CMakeLists.txt` 为准。
- `examples/postprocess` 演示后处理，`examples/paper` 演示纹理与着色器参数，`examples/grid` 与 `examples/shape` 演示网格渲染器与场景对象。
