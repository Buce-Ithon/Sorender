#ifndef SORENDER_OBJECT_SCENE_H
#define SORENDER_OBJECT_SCENE_H

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SorenderObject/Bounds.h"
#include "SorenderObject/Object.h"
#include "SorenderObject/ObjectRegistry.h"
#include "SorenderObject/Selection.h"
#include "SorenderParams/ParameterSet.h"

namespace SorenderObject {

// 场景：拥有所有对象，并提供命中测试、区域查询、合并组、选择、参数绑定与文本保存。
//
// 对象的 ID 在场景内唯一且不会被复用；添加顺序即绘制顺序（靠后的对象在上层）。
// 绑定参数后，新增对象会自动注册参数（前缀 object.<id>），删除对象会移除它的参数。
// 场景的生命周期应短于绑定的 ParameterSet，或者在销毁前调用 unbindParameters。
class Scene {
public:
    Scene() = default;
    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;
    Scene(Scene &&) noexcept = default;
    Scene &operator=(Scene &&) noexcept = default;
    ~Scene() = default;

    // 添加对象并返回新的 ID
    ObjectId add(std::unique_ptr<Object> object);

    // 删除对象（同时从选择与参数中移除）。对象不存在时返回 false
    bool remove(ObjectId id);

    // 删除全部对象
    void clear();

    [[nodiscard]] Object *find(ObjectId id);
    [[nodiscard]] const Object *find(ObjectId id) const;
    [[nodiscard]] std::vector<ObjectId> ids() const;
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

    // 包含 point 的最上层对象
    [[nodiscard]] std::optional<ObjectId> hitTest(glm::vec2 point) const;

    // 包围盒与 box 相交的全部对象
    [[nodiscard]] std::vector<ObjectId> overlapping(const Bounds &box) const;

    // 合并组。group 把这些对象设为同一组，组号在场景内唯一
    void group(const std::vector<ObjectId> &ids);

    // 解除 id 所在的组（组内其他对象也一起解除）
    void ungroup(ObjectId id);

    // id 所在组的全部成员（没有合并时只有 id 自己，且包含 id）
    [[nodiscard]] std::vector<ObjectId> groupMembers(ObjectId id) const;

    // 移动 id 所在组的全部成员
    void translateGroup(ObjectId id, glm::vec2 delta);

    // 带碰撞的移动：先沿 x、再沿 y 移动，遇到其他对象的包围盒时停在接触处（因此可以沿墙滑动）。
    // 只接触边界不算碰撞。返回实际移动的距离
    glm::vec2 moveWithCollision(ObjectId id, glm::vec2 delta);

    // 推进重力模拟 dt 秒：有重力的对象加速下落（对象独立下落，不随组移动）。
    // 实体落到其他实体上时停止，速度清零。返回本步是否有对象移动（没有移动说明已经静止）
    bool step(float dt);

    // id 所在组的包围盒（没有合并时就是对象自己的包围盒）
    [[nodiscard]] Bounds groupBounds(ObjectId id) const;

    [[nodiscard]] Selection &selection() noexcept { return selection_; }
    [[nodiscard]] const Selection &selection() const noexcept { return selection_; }

    // 把所有对象的属性注册到参数集合（前缀 object.<id>），之后新增的对象也会自动注册
    void bindParameters(Sorender::params::ParameterSet &set);
    void unbindParameters();

    // 文本格式，每个对象一行：
    //   object <类型> <ID> <组号> 字段名=数值 ...
    // 行以 # 开头视为注释。loadText 会替换场景中的全部对象，格式错误时抛出 std::runtime_error 并指出行号
    [[nodiscard]] std::string toText();
    void loadText(std::string_view text, const ObjectRegistry &registry);

private:
    struct Entry {
        ObjectId id;
        std::unique_ptr<Object> object;
    };

    [[nodiscard]] Entry *entry(ObjectId id);
    [[nodiscard]] const Entry *entry(ObjectId id) const;
    [[nodiscard]] static std::string prefixFor(ObjectId id);
    ObjectId insert(ObjectId id, std::unique_ptr<Object> object);
    void pushOutOfSolids(Object &mover, ObjectId id);

    std::vector<Entry> entries_;
    ObjectId nextId_ = 1;
    int nextGroup_ = 0;
    Selection selection_;
    Sorender::params::ParameterSet *bound_ = nullptr;
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_SCENE_H
