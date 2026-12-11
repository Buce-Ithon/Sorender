// 预设与序列化、所有权约定、inspect 约定的测试（不需要窗口）
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/Preset.h"

namespace fs = std::filesystem;
namespace params = Sorender::params;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

template <typename Fn>
bool throwsAny(Fn &&fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}

struct Collider {
    glm::vec2 offset{0.0f};
    glm::vec2 size{1.0f};

    template <typename I>
    void inspect(I &in) {
        in.field("offset", offset);
        in.field("size", size, {.min = 0.0f});
    }
};

struct Transform {
    float rotation = 0.0f;

    template <typename I>
    void inspect(I &in) {
        in.field("rotation", rotation, {.min = -360.0f, .max = 360.0f});
    }
};

struct Rect {
    bool visible = true;
    glm::vec2 position{0.0f};
    Transform transform;
    std::optional<Collider> collider;
    float area = 4.0f;

    template <typename I>
    void inspect(I &in) {
        in.field("visible", visible);
        in.field("position", position, {.step = 0.01f});
        in.nested("transform", transform);
        in.optional("collider", collider);
        in.readonly("area", area);
    }
};

static_assert(params::Inspectable<Rect>, "Rect 满足 inspect 约定");
static_assert(!std::is_copy_constructible_v<params::ParameterSet>,
              "参数集合禁止复制（所有权约定）");

int runTests() {
    // 预设：捕获、文本往返
    params::ParameterSet set;
    set.add("angle", 45.5f);
    set.add("count", 3);
    set.add("clip", true);
    set.add("tint", glm::vec3(0.1f, 0.2f, 0.3f));
    set.add("color", glm::vec4(1.0f, 0.5f, 0.25f, 0.125f));
    set.add("offset", glm::vec2(-1.0f, 2.5f));

    const params::Preset captured = params::capturePreset(set, "My preset name");
    const std::string text = params::toText(captured);
    const params::Preset parsed = params::fromText(text);
    check(parsed.name == "My preset name", "预设名称（含空格）往返保持不变");
    check(parsed.values == captured.values, "文本往返后数值完全一致（浮点无精度损失）");

    // 应用预设：变化的值被写回，未知与类型不一致的被跳过
    set.set("angle", 0.0f);
    set.set("count", 0);
    params::Preset edited = captured;
    edited.values["angle"] = 90.0f;
    edited.values["unknown"] = 1.0f;
    edited.values["count"] = 2.5f;  // 类型不一致
    const auto skipped = params::applyPreset(set, edited);
    check(set.get<float>("angle") == 90.0f, "预设中的值被应用");
    check(set.get<int>("count") == 0, "类型不一致的值不被应用");
    check(skipped.size() == 2, "被跳过的参数被报告");

    // 文件往返
    const fs::path dir = fs::temp_directory_path() / "sorender_test_preset";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path file = dir / "look.preset";
    params::saveFile(captured, file);
    const params::Preset loaded = params::loadFile(file);
    check(loaded.values == captured.values && loaded.name == captured.name,
          "保存到文件后加载，内容一致");

    // 格式错误应当报错，并指出行号
    check(throwsAny([] { params::fromText("name x\nangle f\n"); }), "缺少数值时报错");
    check(throwsAny([] { params::fromText("name x\nangle q 1\n"); }), "未知类型时报错");
    check(throwsAny([] { params::fromText("name x\nangle f abc\n"); }), "数值无法解析时报错");
    check(throwsAny([] { params::fromText("name x\nangle b 2\n"); }), "布尔值非法时报错");
    check(throwsAny([] { params::fromText("name x\nangle f 1\nangle f 2\n"); }), "重复的参数报错");
    check(throwsAny([] { params::loadFile("does_not_exist.preset"); }), "文件不存在时报错");

    // 所有权：参数集合禁止复制，移除前缀后绑定失效
    float external = 1.0f;
    set.bind("external.value", external);
    set.removePrefix("external.");
    check(!set.has("external.value"), "removePrefix 移除绑定参数");
    check(set.has("angle"), "removePrefix 不影响其他参数");

    // inspect 约定
    Rect rect;
    params::ParameterSet scene;
    params::inspectInto(scene, "rect", rect);
    check(scene.has("rect.visible") && scene.has("rect.position"), "inspect 注册普通字段");
    check(scene.has("rect.transform.rotation"), "inspect 注册嵌套对象的字段");
    check(scene.has("rect.collider") && !scene.has("rect.collider.offset"),
          "可选对象关闭时只注册开关");
    check(scene.info("rect.position").step == 0.01f, "字段的元数据被保留");

    scene.set("rect.position", glm::vec2(3.0f, -2.0f));
    check(rect.position == glm::vec2(3.0f, -2.0f), "参数写入直接作用于对象字段");
    rect.visible = false;
    check(scene.get<bool>("rect.visible") == false, "对象字段的改变可以从参数读到");

    scene.set("rect.collider", true);
    check(rect.collider.has_value(), "开关打开时对象被创建");
    params::inspectInto(scene, "rect", rect);  // 结构变化后刷新
    check(scene.has("rect.collider.offset"), "刷新后注册可选对象的字段");
    scene.set("rect.collider.size", glm::vec2(5.0f, 6.0f));
    check(rect.collider->size == glm::vec2(5.0f, 6.0f), "可选对象的字段可以调节");
    scene.set("rect.collider.size", glm::vec2(-5.0f, 6.0f));
    check(rect.collider->size.x == 0.0f, "字段的范围限制仍然生效");

    // 开关关闭：对象被销毁，但未刷新时内部字段仍然注册，读取为默认值，写入被忽略
    scene.set("rect.collider", false);
    check(!rect.collider.has_value(), "开关关闭时对象被销毁");
    check(scene.get<glm::vec2>("rect.collider.size") == glm::vec2(0.0f),
          "对象关闭后读取内部字段返回默认值，而不是访问已销毁的数据");
    scene.set("rect.collider.size", glm::vec2(7.0f, 7.0f));
    check(!rect.collider.has_value(), "对象关闭后写入内部字段被忽略，不会重新创建对象");

    // 重新打开（未刷新）：内部字段重新生效，并指向同一块存储
    scene.set("rect.collider", true);
    check(rect.collider.has_value() && scene.get<glm::vec2>("rect.collider.size") == glm::vec2(1.0f),
          "重新打开后对象被创建，字段为 Collider 的默认值");
    scene.set("rect.collider.size", glm::vec2(2.0f, 3.0f));
    check(rect.collider->size == glm::vec2(2.0f, 3.0f), "重新打开后字段可以写入");
    scene.set("rect.collider", false);

    rect.area = 9.0f;
    scene.sample();
    check(scene.monitorValue("rect.area") == 9.0f, "只读字段作为监控记录");

    // 刷新是幂等的，移除后对象不受影响
    params::inspectInto(scene, "rect", rect);
    params::inspectInto(scene, "rect", rect);
    check(scene.has("rect.visible"), "重复注册不会出错");
    scene.removePrefix("rect.");
    check(!scene.has("rect.visible") && rect.visible == false, "removePrefix 移除对象的参数，不改变对象本身");

    if (failures == 0) std::cout << "test_15: all checks passed\n";
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main() {
    try {
        return runTests();
    } catch (const std::exception &e) {
        std::cerr << "Uncaught exception: " << e.what() << '\n';
        return 1;
    }
}
