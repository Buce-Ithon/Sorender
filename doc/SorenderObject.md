# SorenderObject：图形对象库

SorenderObject 管理场景中的图形对象：对象的数据、几何操作（包围盒、命中测试）、碰撞移动、重力、合并组、选择、参数绑定与文本保存。

**它不依赖 OpenGL 与 ImGui**，只依赖 SorenderParams 的 inspect 约定。因此所有逻辑都可以在没有窗口的环境中测试（`test/test_20.cpp`）。绘制由 `Sorender::render::GridRenderer` 完成，转换由示例程序负责。

命名空间：`SorenderObject`。头文件位于 `SorenderObject/include/SorenderObject/`：

| 头文件 | 内容 |
|---|---|
| `Bounds.h` | 轴对齐包围盒 |
| `Object.h` | 对象基类、字段读写器 |
| `RectObject.h` | 矩形 |
| `PlayerObject.h` | 玩家（矩形的子类型） |
| `Selection.h` | 选择状态 |
| `ObjectRegistry.h` | 类型注册表 |
| `Scene.h` | 场景：对象管理、碰撞、重力、合并、参数与文本 |

---

## 1. 包围盒：`Bounds`（`Bounds.h`）

```cpp
struct Bounds {
    glm::vec2 min, max;                   // 左下角、右上角
    glm::vec2 size() const;
    bool contains(glm::vec2 point) const; // 边界上也算
    bool overlaps(const Bounds &other) const;   // 只接触边界也算相交
    Bounds united(const Bounds &other) const;   // 最小的包含两者的包围盒
};
```

- 包围盒本身不关心单位，由调用方决定（示例中使用网格的格）。
- `overlaps` 使用闭区间，适合查询；碰撞检测使用的是另一套严格判断（见第 4 节）。

---

## 2. 对象基类：`Object`（`Object.h`）

所有图形对象的基类。

### 必须实现的接口

| 虚函数 | 说明 |
|---|---|
| `std::string_view type() const` | 类型名，如 `"rect"`，用于注册表与文本格式 |
| `Bounds bounds() const` | 视觉包围盒 |
| `void translate(glm::vec2 delta)` | 平移 |
| `void bindParameters(ParameterSet&, const std::string &prefix)` | 把属性注册为参数（前缀形如 `object.3`） |
| `void writeFields(ObjectWriter&)` / `void readFields(ObjectReader&)` | 字段的文本读写 |

`contains(point)` 默认使用包围盒，非矩形对象可以覆盖。

### 基础属性（所有对象共有）

由 `inspectBase` 注册，具体类型的 `inspect` 必须先调用它：

| 成员 | 默认 | 说明 |
|---|---|---|
| `solid` | `true` | 是否实体。实体有碰撞箱，并阻挡其他实体的移动 |
| `gravity` | `0` | 重力加速度（格/秒²），正值向下，范围 ±30 |
| `collisionPadding` | `0` | 碰撞箱边距（格），范围 -0.5 到 2 |
| `fallSpeed` | `0` | 下落速度（格/秒），正值向上。由 `Scene::step` 维护，**不保存** |

- `collisionBox()`：包围盒向四周扩展 `collisionPadding` 得到的碰撞箱。边距为负时收缩，但尺寸不会小于零。
- `groupId()`：合并组编号，`-1` 表示没有合并。组由 `Scene` 管理。

### 字段读写约定

同一个 `inspect` 方法同时用于参数绑定和文本保存：

```cpp
template <typename I>
void inspect(I &in) {
    Object::inspectBase(in);                       // 基础属性
    in.field("x", position.x, {.min = -1000.0f, .max = 1000.0f, .step = 0.01f});
}
```

- `ObjectWriter` / `ObjectReader` 目前只支持 `float` 与 `bool` 字段（`bool` 写成 `1` 或 `0`）。
- 对象的 `inspect` **只能使用 `field`**，不能使用 SorenderParams 的 `nested`、`optional`、`readonly`。

---

## 3. 具体类型

### `RectObject`（`RectObject.h`）

矩形，由左下角 `position` 与宽高 `size` 描述。类型名 `rect`。

| 字段（参数名 / 文本名） | 说明 |
|---|---|
| `x`, `y` | 左下角坐标 |
| `width`, `height` | 宽（x 方向）与高（y 方向），最小 0.01 |

`bounds()` 返回 `{position, position + size}`，`translate` 改变 `position`。

```cpp
auto box = std::make_unique<obj::RectObject>(glm::vec2(1, 1), glm::vec2(2, 3));
```

### `PlayerObject`（`PlayerObject.h`）

玩家，`RectObject` 的 `final` 子类型，类型名 `player`。额外字段：

| 字段 | 说明 |
|---|---|
| `speed` | 每秒移动的格数，范围 0.5–20 |

玩家的移动通常由输入驱动，并通过 `Scene::moveWithCollision` 与其他实体碰撞。

---

## 4. 场景：`Scene`（`Scene.h`）

`Scene` 拥有所有对象。对象的 ID 在场景内唯一，且**不会被复用**。添加顺序就是绘制顺序（后添加的在上层）。

### 对象管理

```cpp
obj::Scene scene;
obj::ObjectId id = scene.add(std::make_unique<obj::RectObject>(...));
scene.remove(id);                 // 同时从选择与参数中移除
scene.clear();                    // 删除全部对象
obj::Object *o = scene.find(id);  // 不存在时为 nullptr
auto all = scene.ids();           // 按添加顺序
scene.size();
```

### 查询

| 方法 | 说明 |
|---|---|
| `hitTest(point)` | 包含 `point` 的最上层对象（后添加的优先），没有则为空 |
| `overlapping(box)` | 包围盒与 `box` 相交的所有对象 |

### 合并组

```cpp
scene.group({a, b, c});           // 设为同一组，组号在场景内唯一
scene.groupMembers(a);            // 包含 a 自己的全部成员
scene.translateGroup(a, delta);   // 整组平移（不做碰撞检测）
scene.groupBounds(a);             // 组的包围盒（成员的并集）
scene.ungroup(a);                 // 解除 a 所在的整组
```

- 没有合并的对象，`groupMembers` 只返回它自己。
- 删除组内的成员时，其余成员仍保持同组。

### 选择

```cpp
obj::Selection &sel = scene.selection();
sel.select(id);          // 当前选中（用于编辑）
sel.deselect();
sel.mark(id, true);      // 勾选（用于多选操作，如合并）
sel.isMarked(id);
sel.marked();            // 全部勾选的对象
sel.clearMarks();
```

对象被删除时，`Scene::remove` 会自动调用 `forget`，去掉它的选中与勾选。

### 碰撞移动：`moveWithCollision`

```cpp
glm::vec2 moved = scene.moveWithCollision(player, glm::vec2(dx, dy));
```

这是实体之间碰撞的核心，返回**实际移动**的距离。规则：

1. 非实体直接移动，不做碰撞检测。
2. **移动前**先把与其他实体严格重叠的对象推到穿透最浅的一侧（推到边界外侧 `1e-4` 处）。这种重叠可能来自拖动或属性编辑。
3. **扫掠 AABB**：把移动对象的左下角视为一个点，每个障碍物的碰撞箱向外扩展移动对象的尺寸（闵可夫斯基和），然后求点沿位移方向第一次进入扩展区域的时间。
4. 停在接触点（距离障碍物 `1e-4`），然后沿接触面滑动：去掉垂直于接触面的分量，继续移动剩余距离。最多 4 轮。
5. 如果对象已经处于扩展区域内（距离障碍物不超过 `1e-4`），朝障碍物移动时在穿透最浅的轴上阻挡。

结果：

- 只接触边界不算碰撞，贴着墙时仍可以移动。
- 可以沿墙滑动。
- 不会因为单步位移较大而穿过薄的实体（扫掠测试覆盖整段位移）。

```cpp
// 玩家每帧移动：方向归一化后乘以速度与时间
glm::vec2 step = glm::normalize(direction) * player->speed * dt;
scene.moveWithCollision(playerId, step);
```

### 重力：`step`

```cpp
bool moved = scene.step(dt);   // 推进重力模拟 dt 秒
```

- 有重力的对象：`fallSpeed -= gravity * dt`，然后按 `fallSpeed * dt` 移动。
- 实体通过 `moveWithCollision` 移动，被挡住时速度清零（落地或碰到顶部）。
- 非实体直接移动，穿过其他对象。
- 对象独立下落，**不随组移动**。
- 返回值表示本步是否有对象移动。静止后返回 `false`，调用方据此停止请求重绘。

### 参数绑定

```cpp
scene.bindParameters(parameters);  // 所有对象的属性注册为 object.<id>.*
// 之后新增的对象自动注册，删除的对象自动移除参数
scene.unbindParameters();
```

- 参数名例如 `object.3.x`、`object.3.solid`、`object.3.gravity`。
- 场景的生命周期应短于绑定的 `ParameterSet`，或在销毁前调用 `unbindParameters`。

### 文本保存与加载

```cpp
std::string text = scene.toText();          // 每个对象一行
scene.loadText(text, registry);             // 替换全部对象
```

格式：

```
object rect 1 -1 solid=1 gravity=0 padding=0 x=0.1 y=-2.25 width=3.5 height=0.3
object player 2 -1 solid=1 gravity=0 padding=0 x=0 y=0 width=1 height=1 speed=4
```

- 第一列是 `object`，然后是类型名、ID、组号（`-1` 表示没有合并），最后是 `字段=数值`。
- 以 `#` 开头的行是注释，空行被忽略。
- `loadText` 保留 ID 与组号，并更新内部计数器，之后新增的 ID 不会与之冲突。
- 格式错误（未知类型、缺少字段、ID 重复、数值无效）抛出 `std::runtime_error`，信息包含行号。
- 运行时状态（如 `fallSpeed`）不保存。

---

## 5. 注册表：`ObjectRegistry`（`ObjectRegistry.h`）

类型名到创建函数的映射，文本加载时使用：

```cpp
obj::ObjectRegistry registry;
registry.add<obj::RectObject>();      // 需要 T::kType
registry.add<obj::PlayerObject>();
auto o = registry.create("rect");     // 未知类型返回 nullptr
registry.types();                     // 已注册的类型名
```

新增对象类型的步骤：

1. 继承 `Object`（或 `RectObject`），实现接口。
2. 定义 `static constexpr std::string_view kType = "name";`。
3. 在 `inspect` 中调用 `Object::inspectBase(in)` 并注册字段。
4. 调用 `registry.add<T>()`。

---

## 6. 实现要点

- 场景用 `std::vector<Entry>` 保存对象，ID 线性查找（对象数量在百级，足够）。
- 合并组用整数组号标记，组号在场景内单调递增，不会复用。
- 参数绑定的前缀为 `object.<id>`，ID 不复用，所以删除对象后参数不会与新对象冲突。
- `toText` 不是 `const`，因为字段读写接口使用非 const 引用（与参数的 `inspect` 约定一致）。

---

## 7. 已知限制

- **拖动不做碰撞检测**：`translateGroup` 和界面上的滑条编辑直接修改位置，实体可能被拖进其他实体。之后用 `moveWithCollision` 移动时会被推出重叠，但拖动过程中会穿过。
- **组移动与重力不协调**：组内成员的重力独立计算，组会分开下落。
- **非实体重力不为零会一直下落**：没有边界时会一直运动，调用方需要自己处理。
- **文本格式只支持 `float` 与 `bool`**：其他类型的字段需要扩展 `ObjectWriter` / `ObjectReader`。
- Box2D 目前没有集成进对象库。碰撞是 AABB 之间的自定义实现。
