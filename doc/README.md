# Sorender 文档

Sorender 由四个库组成，按依赖关系分层。每个库都有独立的文档，详细说明接口、实现与用法。

| 库 | CMake 目标 | 职责 | 文档 |
|---|---|---|---|
| Sorender | `Sorender::Sorender` | OpenGL 渲染核心：窗口、着色器、纹理、缓冲、渲染目标、2D 网格渲染器 | [Sorender.md](Sorender.md) |
| SorenderParams | `SorenderParams::SorenderParams` | 参数系统：参数集合、监控、预设、inspect 约定、着色器参数映射 | [SorenderParams.md](SorenderParams.md) |
| SorenderObject | `SorenderObject::SorenderObject` | 图形对象模型：对象、场景、合并组、选择、碰撞箱与重力，不依赖 GL | [SorenderObject.md](SorenderObject.md) |
| SorenderUI | `SorenderUI::SorenderUI` | 控制面板：基于 ImGui（Docking + 多视口）的独立窗口与参数面板组件 | [SorenderUI.md](SorenderUI.md) |

## 依赖关系

```
SorenderUI ──► SorenderParams ──► Sorender ──► glad / glm / SDL3
     │                 ▲
     └──► vendor (ImGui)
SorenderObject ──► SorenderParams
```

- `Sorender` 只依赖 OpenGL（glad）、glm 与 SDL3。`stb` 仅在内部用于图片加载。
- `SorenderParams` 依赖 `Sorender`（着色器接口）。
- `SorenderObject` 依赖 `SorenderParams`（inspect 约定），**不依赖 OpenGL 与 ImGui**，因此可以在没有窗口的环境中测试。
- `SorenderUI` 依赖 `SorenderParams`（参数显示）与 vendor 中的 ImGui。
- Box2D 通过 `vendor` 目标提供（`box2d::box2d`），目前尚未集成进对象库。

各库的分层原则：**渲染不知道对象，对象不知道渲染，界面只显示与反馈数据**。示例程序负责把它们连接起来。

## 目录结构

```
Sorender/            库源码（include/Sorender 为公共头文件）
SorenderParams/      参数库
SorenderObject/      对象库
SorenderUI/          界面库
vendor/              第三方库（SDL3、glad、glm、ImGui、stb、Box2D）
test/                单元与 GL 测试（test_N 可执行文件，由 ctest 运行）
examples/            示例程序（example_* 可执行文件）
doc/                 本文档
```

## 头文件的包含方式

公共头文件位于各库的 `include/` 目录下，包含路径以库内的子目录为起点：

```cpp
#include "core/Shader.h"              // Sorender
#include "render/GridRenderer.h"      // Sorender
#include "SorenderParams/ParameterSet.h"
#include "SorenderObject/Scene.h"
#include "SorenderUI/UIWindow.h"
```

链接时只需要链接需要的目标，CMake 会自动传递依赖：

```cmake
target_link_libraries(my_app PRIVATE SorenderUI::SorenderUI SorenderObject::SorenderObject)
```

## 命名空间

| 命名空间 | 内容 |
|---|---|
| `Sorender` | 窗口、着色器、纹理、缓冲、GL 对象、`RedrawScheduler` |
| `Sorender::render` | 全屏绘制、网格、渲染目标、后处理、渲染状态、ShaderSizing |
| `Sorender::io` | 图片加载、文本读取、路径解析 |
| `Sorender::diagnostics` | GL 错误检查与调试输出 |
| `Sorender::params` | 参数系统、预设、inspect、着色器参数映射（SorenderParams） |
| `SorenderObject` | 图形对象、场景、选择、注册表（SorenderObject） |
| `SorenderUI` | 控制面板与参数组件（SorenderUI） |

## 通用约定

### 资源所有权

- OpenGL 资源（`Shader`、`Texture2D`、`Buffer`、`Framebuffer` 等）都是**移动语义、禁止复制**。复制会导致同一个 GL 对象被释放两次。
- 绑定参数的对象（`ParameterSet::bind`、`Scene::bindParameters`）由调用方保证生命周期：**被绑定的外部变量必须比参数集合活得久**，销毁对象前要调用 `removePrefix` 或 `unbindParameters`。

### 状态恢复

- 绑定 GL 对象的函数（如 `Buffer::upload`、`Framebuffer` 相关函数）会用 RAII 守卫恢复调用前的绑定，避免破坏调用方的状态。
- 需要切换 OpenGL 上下文的操作（如 `UIWindow::render`）会在返回前恢复原来的上下文。

### 错误处理

- 构造失败、编译失败、格式错误通常抛出 `std::runtime_error`（或 `std::invalid_argument` / `std::out_of_range` 表示参数错误）。
- 窗口初始化是例外：`SDLOpenGLWindow::initialize` 与 `UIWindow::initialize` 返回 `bool`，错误信息通过 `getError()` 获得。
- GL 错误通过 `Sorender::diagnostics::checkError()` 检查，发现错误时抛出异常并包含调用位置。

### 线程

所有 OpenGL 调用都必须在创建窗口的同一线程中进行。

### 按需重绘

窗口空闲时不需要每帧绘制。`Sorender::RedrawScheduler` 与 `SorenderUI::UIWindow` 配合，可以只在事件、参数改动或动画进行时绘制。详见 [Sorender.md](Sorender.md) 中的 `RedrawScheduler` 一节。

## 构建

项目使用 CMake 和预设（`CMakePresets.json` / `CMakeUserPresets.json`）：

```powershell
cmake --preset ninja-local-debug
cmake --build --preset ninja-local-debug --parallel 1
ctest --test-dir .\build\ninja\debug\ --output-on-failure
```

编译器的选择与注意事项见仓库的 `CMakeUserPresets.json`。Box2D 的 C 源文件需要能找到 C 标准头文件（如 `stdbool.h`），MSVC 下需要在 VS 开发者环境中构建。
