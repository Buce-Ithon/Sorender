// SorenderObject 的测试（不需要窗口）：几何与命中测试、合并组、选择、参数绑定与文本往返、碰撞、重力
#include <cmath>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>

#include "SorenderObject/PlayerObject.h"
#include "SorenderObject/RectObject.h"
#include "SorenderObject/Scene.h"
#include "SorenderObject/ObjectRegistry.h"
#include "SorenderParams/ParameterSet.h"

namespace obj = SorenderObject;
namespace params = Sorender::params;

namespace {

int failures = 0;

constexpr float kTolerance = 1e-3f;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

bool near(float a, float b) { return std::abs(a - b) < kTolerance; }

obj::ObjectId addRect(obj::Scene &scene, glm::vec2 position, glm::vec2 size) {
    return scene.add(std::make_unique<obj::RectObject>(position, size));
}

// 严格重叠：实体之间不允许出现（只接触边界不算）
bool strictlyOverlaps(const obj::Bounds &a, const obj::Bounds &b) {
    return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}

}  // namespace

int main() {
    // 几何
    obj::RectObject rect(glm::vec2(1.0f, 2.0f), glm::vec2(3.0f, 4.0f));
    check(rect.bounds().min == glm::vec2(1.0f, 2.0f) && rect.bounds().max == glm::vec2(4.0f, 6.0f),
          "矩形的包围盒由左下角与宽高决定");
    check(rect.contains(glm::vec2(4.0f, 6.0f)), "边界上的点属于矩形");
    check(!rect.contains(glm::vec2(4.1f, 6.0f)), "矩形外的点不属于矩形");
    rect.translate(glm::vec2(1.0f, -1.0f));
    check(rect.position == glm::vec2(2.0f, 1.0f), "平移改变左下角");

    obj::Bounds a{glm::vec2(0.0f), glm::vec2(2.0f)};
    obj::Bounds b{glm::vec2(2.0f, 0.0f), glm::vec2(4.0f)};
    obj::Bounds c{glm::vec2(3.0f), glm::vec2(5.0f)};
    check(a.overlaps(b), "只接触边界也算相交");
    check(!a.overlaps(c), "分开的包围盒不相交");
    check(a.united(c).max == glm::vec2(5.0f), "合并包围盒");

    // 场景：添加、查找、删除、命中测试
    obj::Scene scene;
    const obj::ObjectId first = addRect(scene, glm::vec2(0.0f), glm::vec2(4.0f));
    const obj::ObjectId second = addRect(scene, glm::vec2(2.0f), glm::vec2(4.0f));
    check(scene.size() == 2, "添加两个对象");
    check(scene.find(first) != nullptr && scene.find(999) == nullptr, "按 ID 查找");
    check(scene.hitTest(glm::vec2(3.0f)) == second, "重叠时命中最上层（后添加）的对象");
    check(scene.hitTest(glm::vec2(1.0f)) == first, "只在下层的区域命中下层对象");
    check(!scene.hitTest(glm::vec2(10.0f)).has_value(), "空白处没有命中");
    check(scene.overlapping(obj::Bounds{glm::vec2(5.0f), glm::vec2(6.0f)}).size() == 1,
          "区域查询只返回相交的对象");

    scene.selection().select(second);
    check(scene.remove(second), "删除存在的对象");
    check(!scene.remove(second), "重复删除返回 false");
    check(!scene.selection().primary().has_value(), "删除对象时取消它的选中");
    const obj::ObjectId third = addRect(scene, glm::vec2(0.0f), glm::vec2(1.0f));
    check(third > second, "ID 不会被复用");

    // 合并组
    obj::Scene grouped;
    const obj::ObjectId left = addRect(grouped, glm::vec2(0.0f), glm::vec2(2.0f));
    const obj::ObjectId right = addRect(grouped, glm::vec2(2.0f, 0.0f), glm::vec2(2.0f));
    const obj::ObjectId alone = addRect(grouped, glm::vec2(10.0f), glm::vec2(1.0f));
    grouped.group({left, right});
    check(grouped.find(left)->groupId() == grouped.find(right)->groupId(), "合并后两个对象同组");
    check(grouped.find(alone)->groupId() < 0, "未合并的对象没有组");
    check(grouped.groupMembers(left).size() == 2, "组成员包含两个对象");
    check(grouped.groupMembers(alone) == std::vector<obj::ObjectId>{alone}, "未合并时成员只有自己");

    grouped.translateGroup(left, glm::vec2(1.0f, 0.0f));
    check(grouped.find(right)->bounds().min == glm::vec2(3.0f, 0.0f), "移动组时所有成员一起移动");
    check(grouped.find(alone)->bounds().min == glm::vec2(10.0f), "移动组不影响其他对象");
    check(grouped.groupBounds(left).max == glm::vec2(5.0f, 2.0f), "组的包围盒为成员的并集");

    grouped.ungroup(right);
    check(grouped.find(left)->groupId() < 0, "取消合并时整组解除");

    grouped.group({left, right, alone});
    grouped.remove(alone);
    check(grouped.groupMembers(left).size() == 2, "删除一个成员后其余成员仍同组");

    // 选择
    obj::Selection selection;
    selection.mark(first, true);
    selection.mark(third, true);
    selection.mark(first, true);
    check(selection.marked().size() == 2, "重复标记只保留一次");
    selection.mark(first, false);
    check(!selection.isMarked(first) && selection.isMarked(third), "取消标记只影响指定对象");
    selection.select(third);
    selection.forget(third);
    check(!selection.primary().has_value() && selection.marked().empty(), "forget 同时清除选中与标记");

    // 参数绑定：对象属性出现在参数集合中，修改参数会改变对象，删除对象会移除参数
    params::ParameterSet set;
    obj::Scene bound;
    const obj::ObjectId boundId = addRect(bound, glm::vec2(1.0f, 2.0f), glm::vec2(3.0f));
    bound.bindParameters(set);
    const std::string xName = "object." + std::to_string(boundId) + ".x";
    check(set.has(xName), "绑定后对象属性是参数");
    check(set.get<float>(xName) == 1.0f, "参数的值来自对象");
    set.set(xName, 5.0f);
    check(bound.find(boundId)->bounds().min.x == 5.0f, "修改参数改变对象");

    const obj::ObjectId later = addRect(bound, glm::vec2(0.0f), glm::vec2(1.0f));
    check(set.has("object." + std::to_string(later) + ".width"), "绑定后新增的对象自动注册参数");
    bound.remove(later);
    check(!set.has("object." + std::to_string(later) + ".width"), "删除对象时移除它的参数");

    // 文本往返
    obj::Scene original;
    const obj::ObjectId r1 = addRect(original, glm::vec2(0.1f, -2.25f), glm::vec2(3.5f, 0.3f));
    const obj::ObjectId r2 = addRect(original, glm::vec2(7.0f, 1.0f), glm::vec2(1.0f, 1.0f));
    original.group({r1, r2});
    const std::string text = original.toText();

    obj::ObjectRegistry registry;
    registry.add<obj::RectObject>();
    obj::ObjectRegistry playerTypes;
    playerTypes.add<obj::RectObject>();
    playerTypes.add<obj::PlayerObject>();

    obj::Scene loaded;
    loaded.loadText(text, registry);
    check(loaded.size() == 2, "文本加载得到相同数量的对象");
    check(loaded.find(r1) != nullptr && loaded.find(r2) != nullptr, "文本加载保留对象 ID");
    const auto *restored = dynamic_cast<const obj::RectObject *>(loaded.find(r1));
    check(restored && restored->position == glm::vec2(0.1f, -2.25f) && restored->size == glm::vec2(3.5f, 0.3f),
          "文本往返保留浮点数值");
    check(loaded.find(r1)->groupId() == loaded.find(r2)->groupId() && loaded.find(r1)->groupId() >= 0,
          "文本往返保留组号");
    check(loaded.toText() == text, "再次保存得到相同的文本");

    bool unknownType = false;
    try {
        obj::Scene bad;
        bad.loadText("object circle 1 -1 r=1\n", registry);
    } catch (const std::runtime_error &e) {
        unknownType = std::string(e.what()).find("第 1 行") != std::string::npos;
    }
    check(unknownType, "未知类型抛出异常并指出行号");

    bool missingField = false;
    try {
        obj::Scene bad;
        bad.loadText("# 注释\nobject rect 1 -1 solid=1 gravity=0 padding=0 x=0 y=0 width=1\n", registry);
    } catch (const std::runtime_error &e) {
        missingField = std::string(e.what()).find("第 2 行") != std::string::npos &&
                       std::string(e.what()).find("height") != std::string::npos;
    }
    check(missingField, "缺少字段抛出异常并指出行号与字段名");

    // 碰撞移动（实体之间不允许重叠，停在接触处并可以沿墙滑动）
    obj::Scene walls;
    const obj::ObjectId player = walls.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.0f), glm::vec2(1.0f)));
    walls.add(std::make_unique<obj::RectObject>(glm::vec2(3.0f, 0.0f), glm::vec2(1.0f)));
    glm::vec2 moved = walls.moveWithCollision(player, glm::vec2(5.0f, 0.0f));
    check(near(moved.x, 2.0f) && near(moved.y, 0.0f), "向右移动时停在墙的左侧");
    check(near(walls.find(player)->bounds().max.x, 3.0f), "停下后与墙接触");

    moved = walls.moveWithCollision(player, glm::vec2(1.0f, 0.0f));
    check(near(moved.x, 0.0f), "贴着墙时不能继续靠近");
    moved = walls.moveWithCollision(player, glm::vec2(0.0f, 2.0f));
    check(near(moved.y, 2.0f), "贴着墙时可以沿墙方向移动");
    moved = walls.moveWithCollision(player, glm::vec2(-1.0f, 0.0f));
    check(near(moved.x, -1.0f), "远离墙时可以移动");

    obj::Scene slide;
    const obj::ObjectId runner = slide.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.0f), glm::vec2(1.0f)));
    slide.add(std::make_unique<obj::RectObject>(glm::vec2(2.0f, 0.5f), glm::vec2(1.0f, 1.0f)));
    moved = slide.moveWithCollision(runner, glm::vec2(3.0f, 3.0f));
    check(near(moved.x, 1.0f) && near(moved.y, 3.0f), "斜向移动时被挡住的方向停止，另一方向继续（滑墙）");
    check(slide.moveWithCollision(999, glm::vec2(1.0f)) == glm::vec2(0.0f), "移动不存在的对象不产生位移");

    // 穿透回归：玩家从各个方向反复靠近实体方块，任何时刻都不能与实体重叠
    for (const float stepLength : {0.2f, 0.9f}) {
        obj::Scene arena;
        const obj::ObjectId walker = arena.add(std::make_unique<obj::PlayerObject>(glm::vec2(-1.2f), glm::vec2(1.0f)));
        for (int x = -6; x <= 6; x += 3) {
            for (int y = -6; y <= 6; y += 3) {
                arena.add(std::make_unique<obj::RectObject>(glm::vec2(float(x), float(y)), glm::vec2(1.5f)));
            }
        }
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> angle(0.0f, 6.2831853f);
        int violations = 0;
        for (int i = 0; i < 20000; ++i) {
            const float a = angle(rng);
            arena.moveWithCollision(walker, glm::vec2(std::cos(a), std::sin(a)) * stepLength);
            const obj::Bounds me = arena.find(walker)->collisionBox();
            for (const obj::ObjectId other : arena.ids()) {
                if (other != walker && strictlyOverlaps(me, arena.find(other)->collisionBox())) {
                    ++violations;
                    break;
                }
            }
        }
        check(violations == 0, "玩家不会穿过实体（步长 " + std::to_string(stepLength) + "，20000 步，违规 " +
                                   std::to_string(violations) + " 次）");
    }

    // 穿透回归：玩家已经与实体重叠（例如实体被拖到玩家身上）时，移动不能穿过实体
    {
        // 玩家位于方块 (0,0)-(1.5,1.5) 内部，左侧穿透最浅：应被推到左侧，再向右移动时停在方块前
        obj::Scene inside;
        const obj::ObjectId trapped = inside.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.2f), glm::vec2(1.0f)));
        const obj::ObjectId block = inside.add(std::make_unique<obj::RectObject>(glm::vec2(0.0f), glm::vec2(1.5f)));
        inside.moveWithCollision(trapped, glm::vec2(5.0f, 0.0f));
        const obj::Bounds me = inside.find(trapped)->collisionBox();
        check(!strictlyOverlaps(me, inside.find(block)->collisionBox()), "重叠的玩家被推出实体");
        check(me.max.x <= kTolerance, "被推到穿透最浅的一侧（左侧），向右移动时停在实体前");
    }

    // 实体：非实体没有碰撞箱，不阻挡移动
    obj::Scene ghostWorld;
    const obj::ObjectId ghostPlayer = ghostWorld.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.0f), glm::vec2(1.0f)));
    const obj::ObjectId ghost = ghostWorld.add(std::make_unique<obj::RectObject>(glm::vec2(3.0f, 0.0f), glm::vec2(1.0f)));
    check(ghostWorld.find(ghost)->solid && ghostWorld.find(ghost)->gravity == 0.0f, "默认是实体，重力为零");
    ghostWorld.find(ghost)->solid = false;
    check(ghostWorld.moveWithCollision(ghostPlayer, glm::vec2(5.0f, 0.0f)).x == 5.0f, "非实体不阻挡移动");

    // 碰撞箱边距：碰撞箱比包围盒大，并参与碰撞
    obj::Scene padded;
    const obj::ObjectId paddedPlayer = padded.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.0f), glm::vec2(1.0f)));
    const obj::ObjectId paddedWall = padded.add(std::make_unique<obj::RectObject>(glm::vec2(3.0f, 0.0f), glm::vec2(1.0f)));
    padded.find(paddedWall)->collisionPadding = 0.5f;
    check(padded.find(paddedWall)->collisionBox().min.x == 2.5f, "碰撞箱向四周扩展边距");
    check(near(padded.moveWithCollision(paddedPlayer, glm::vec2(5.0f, 0.0f)).x, 1.5f), "碰撞箱边距参与碰撞");

    // 重力：落到实体地面上后静止，静止时 step 不再报告移动
    obj::Scene falling;
    falling.add(std::make_unique<obj::RectObject>(glm::vec2(-5.0f, -1.0f), glm::vec2(10.0f, 1.0f)));  // 地面，顶部为 y = 0
    const obj::ObjectId ball = falling.add(std::make_unique<obj::RectObject>(glm::vec2(0.0f, 5.0f), glm::vec2(1.0f)));
    falling.find(ball)->gravity = 10.0f;
    int steps = 0;
    while (falling.step(0.05f) && steps < 1000) ++steps;
    check(steps > 0 && steps < 1000, "下落过程中有移动，最终静止");
    check(std::abs(falling.find(ball)->bounds().min.y) < kTolerance, "落在地面上（底边与地面顶部重合）");
    check(falling.find(ball)->fallSpeed == 0.0f, "落地后下落速度清零");
    check(!falling.step(0.05f), "静止后 step 不报告移动");

    // 没有重力的对象不会下落
    obj::Scene still;
    const obj::ObjectId idle = still.add(std::make_unique<obj::RectObject>(glm::vec2(0.0f, 5.0f), glm::vec2(1.0f)));
    check(!still.step(0.1f) && still.find(idle)->bounds().min.y == 5.0f, "重力为零时对象保持不动");

    // 非实体的对象穿过地面下落
    obj::Scene through;
    through.add(std::make_unique<obj::RectObject>(glm::vec2(-5.0f, -1.0f), glm::vec2(10.0f, 1.0f)));
    const obj::ObjectId ghostBall = through.add(std::make_unique<obj::RectObject>(glm::vec2(0.0f, 5.0f), glm::vec2(1.0f)));
    through.find(ghostBall)->gravity = 10.0f;
    through.find(ghostBall)->solid = false;
    for (int i = 0; i < 40; ++i) through.step(0.05f);
    check(through.find(ghostBall)->bounds().min.y < -1.0f, "非实体穿过地面");

    // 新属性随文本保存与加载，并可以作为参数修改
    obj::Scene attributes;
    const obj::ObjectId tagged = attributes.add(std::make_unique<obj::RectObject>(glm::vec2(1.0f), glm::vec2(2.0f)));
    attributes.find(tagged)->solid = false;
    attributes.find(tagged)->gravity = -2.5f;
    attributes.find(tagged)->collisionPadding = 0.25f;
    obj::Scene attributesLoaded;
    attributesLoaded.loadText(attributes.toText(), playerTypes);
    const obj::Object *tag = attributesLoaded.find(tagged);
    check(!tag->solid && tag->gravity == -2.5f && tag->collisionPadding == 0.25f, "实体、重力、边距随文本往返保留");

    params::ParameterSet solidParams;
    attributes.bindParameters(solidParams);
    const std::string solidName = "object." + std::to_string(tagged) + ".solid";
    check(solidParams.get<bool>(solidName) == false, "实体属性作为布尔参数出现");
    solidParams.set(solidName, true);
    check(attributes.find(tagged)->solid, "修改实体参数改变对象");

    if (failures == 0) {
        std::cout << "SorenderObject 测试全部通过\n";
        return 0;
    }
    std::cerr << failures << " 项测试失败\n";
    return 1;
}
