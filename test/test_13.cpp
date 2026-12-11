// ParameterSet 的测试：类型与范围检查、外部绑定、变化通知、重置与监控（不需要窗口）
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "SorenderParams/ParameterSet.h"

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
bool throwsInvalidArgument(Fn &&fn) {
    try {
        fn();
    } catch (const std::invalid_argument &) {
        return true;
    }
    return false;
}

int runTests() {
    params::ParameterSet set;

    // 范围裁剪
    set.add("angle", 45.0f, {.description = "光照角度", .min = 0.0f, .max = 360.0f});
    set.set("angle", 400.0f);
    check(set.get<float>("angle") == 360.0f, "浮点数超出上限时被裁剪");
    set.set("angle", -10.0f);
    check(set.get<float>("angle") == 0.0f, "浮点数低于下限时被裁剪");

    set.add("count", 3, {.min = 0.0f, .max = 10.0f});
    set.set("count", 15);
    check(set.get<int>("count") == 10, "整数超出上限时被裁剪");
    set.set("count", -3);
    check(set.get<int>("count") == 0, "整数低于下限时被裁剪");

    set.add("tint", glm::vec3(0.5f), {.min = 0.0f, .max = 1.0f, .isColor = true});
    set.set("tint", glm::vec3(2.0f, -1.0f, 0.25f));
    const glm::vec3 tint = set.get<glm::vec3>("tint");
    check(tint.x == 1.0f && tint.y == 0.0f && tint.z == 0.25f, "向量按分量裁剪");

    // 类型检查
    check(throwsInvalidArgument([&] { set.get<int>("angle"); }), "读取时类型不匹配抛出异常");
    check(throwsInvalidArgument([&] { set.set("angle", 1); }), "写入时类型不匹配抛出异常");
    check(throwsInvalidArgument([&] { set.add("angle", 1.0f); }), "重复添加同名参数抛出异常");
    check(throwsInvalidArgument([&] { set.get<float>("missing"); }), "读取不存在的参数抛出异常");
    check(!set.has("missing") && set.has("angle"), "has 判断参数是否存在");

    // 外部绑定：读写直接作用于外部变量
    float external = 1.0f;
    set.bind("external", external, {.min = 0.0f, .max = 2.0f});
    check(set.info("external").bound, "绑定参数的 bound 标记为真");
    set.set("external", 5.0f);
    check(external == 2.0f, "通过参数集合写入绑定变量，并被裁剪");
    external = 0.5f;
    check(set.get<float>("external") == 0.5f, "直接修改外部变量后参数集合读到新值");

    // 变化通知：只有值真正改变时才通知
    int notifications = 0;
    std::string lastName;
    set.addListener([&](std::string_view name, const params::ParamValue &) {
        ++notifications;
        lastName = std::string(name);
    });
    set.set("angle", 360.0f);
    const int afterSame = notifications;
    set.set("angle", 90.0f);
    check(notifications == afterSame + 1 && lastName == "angle", "值改变时通知一次");
    set.set("angle", 90.0f);
    check(notifications == afterSame + 1, "值未改变时不通知");

    // 重置
    set.add("gain", 3.0f);
    set.set("gain", 7.0f);
    set.reset("gain");
    check(set.get<float>("gain") == 3.0f, "reset 恢复默认值");
    set.set("gain", 9.0f);
    set.resetAll();
    check(set.get<float>("gain") == 3.0f, "resetAll 恢复全部参数");

    // 元数据
    set.add("clip", true, {.description = "裁剪到图片边界"});
    const params::ParamInfo &info = set.info("clip");
    check(info.type == params::ParamType::Bool && info.description == "裁剪到图片边界",
          "元数据包含类型与说明");
    check(set.info("tint").isColor, "颜色参数的 isColor 标记为真");
    check(set.infos().size() == 6, "infos 列出全部参数");

    // 空名称与监控
    check(throwsInvalidArgument([&] { set.add("", 1.0f); }), "空名称抛出异常");

    int counter = 0;
    set.watch("frames", "已采样次数", [&] { return static_cast<float>(++counter); }, 3);
    for (int i = 0; i < 5; ++i) set.sample();
    const auto &history = set.history("frames");
    check(history.size() == 3, "历史长度不超过上限");
    check(history.front() == 3.0f && history.back() == 5.0f, "历史保留最新的样本");
    check(set.monitorValue("frames") == 5.0f, "monitorValue 返回最新样本");
    check(set.monitorNames().size() == 1, "monitorNames 列出监控");
    check(throwsInvalidArgument([&] {
              set.watch("frames", "重复", [] { return 0.0f; });
          }),
          "重复的监控名抛出异常");

    if (failures == 0) std::cout << "test_13: all checks passed\n";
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
