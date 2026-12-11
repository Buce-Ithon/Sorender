// UIWindow 的测试：宿主窗口与上下文恢复、切换键、按键绑定、隐藏时渲染，以及面板内容的执行
#include <iostream>
#include <string>

#include "SDL3/SDL.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderUI/UIWindow.h"
#include "SorenderUI/Widgets.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "glad/glad.h"

namespace params = Sorender::params;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

SDL_Event keyDown(SDL_Keycode key) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = key;
    return event;
}

}  // namespace

int main() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("UI 测试（渲染窗口）", 320, 240)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    SorenderUI::UIWindow ui;
    check(ui.initialize("UI 测试（面板）", 240, 180), "面板窗口创建成功");
    check(SDL_GL_GetCurrentContext() == window.getContext(), "创建面板后恢复渲染窗口的上下文");
    check(ui.windowID() != 0, "面板窗口有有效的 ID");

    params::ParameterSet set;
    set.add("test.value", 1.0f, {.min = 0.0f, .max = 2.0f});
    set.add("test.count", 3, {.min = 0.0f, .max = 10.0f});
    set.add("test.flag", true);
    set.add("test.color", glm::vec4(1.0f), {.isColor = true});
    set.watch("test.monitor", "", [] { return 0.5f; }, 16);
    set.sample();

    const std::string vertex = "#version 330 core\nvoid main() { gl_Position = vec4(0.0); }\n";
    const std::string fragment =
        "#version 330 core\nuniform float uAmount;\nout vec4 color;\n"
        "void main() { color = vec4(uAmount); }\n";
    Sorender::Shader shader = Sorender::Shader::fromSource(vertex, fragment);
    check(shader.sourceOrigin().empty(), "未给出来源时来源说明为空");
    Sorender::Shader withOrigin =
        Sorender::Shader::fromSource(vertex, fragment, "demo/shader.frag");
    Sorender::Shader moved = std::move(withOrigin);
    check(moved.sourceOrigin() == "demo/shader.frag", "移动后保留来源说明");

    SorenderUI::PresetPanel presets("ui_test_preset.txt");
    presets.add(params::capturePreset(set, "初始"));

    ui.addPanel("参数", [&] {
        SorenderUI::drawParameters(set);
        SorenderUI::drawMonitors(set);
    });
    ui.addPanel("着色器", [&] { SorenderUI::drawShaderInfo(shader); });
    ui.addPanel("预设", [&] { presets.draw(set); });

    while (glGetError() != GL_NO_ERROR) {
    }
    for (int i = 0; i < 3; ++i) {
        set.sample();
        ui.render();
    }
    check(glGetError() == GL_NO_ERROR, "渲染面板时渲染窗口没有 GL 错误");
    check(SDL_GL_GetCurrentContext() == window.getContext(), "渲染后恢复渲染窗口的上下文");
    check(ui.visible(), "默认可见");
    check(!ui.wantsTextInput(), "没有文本输入时不接收文本");

    ui.processEvent(keyDown(SDLK_SLASH));
    check(!ui.visible(), "/ 键隐藏面板");
    ui.render();
    check(SDL_GL_GetCurrentContext() == window.getContext(), "隐藏时渲染后恢复渲染窗口的上下文");
    ui.processEvent(keyDown(SDLK_SLASH));
    check(ui.visible(), "再次按 / 显示面板");

    ui.setToggleKey(SDLK_F1);
    ui.processEvent(keyDown(SDLK_SLASH));
    check(ui.visible(), "改键后 / 不再切换");
    ui.processEvent(keyDown(SDLK_F1));
    check(!ui.visible(), "新的切换键 F1 生效");
    ui.show();

    ui.beginToggleKeyCapture();
    check(ui.capturingToggleKey(), "进入按键绑定状态");
    ui.processEvent(keyDown(SDLK_F2));
    check(ui.toggleKey() == SDLK_F2 && !ui.capturingToggleKey(), "绑定的按键成为切换键");
    check(ui.visible(), "绑定时按下的键不触发切换");

    ui.beginToggleKeyCapture();
    ui.processEvent(keyDown(SDLK_ESCAPE));
    check(ui.toggleKey() == SDLK_F2 && !ui.capturingToggleKey(), "Esc 取消绑定，切换键不变");

    ui.processEvent(keyDown(SDLK_F2));
    check(!ui.visible(), "F2 隐藏面板");
    ui.processEvent(keyDown(SDLK_F2));
    check(ui.visible(), "F2 再次显示面板");

    SDL_Event closeEvent{};
    closeEvent.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    closeEvent.window.windowID = ui.windowID();
    ui.processEvent(closeEvent);
    check(!ui.visible(), "关闭面板窗口只是隐藏");
    ui.show();

    if (failures == 0) {
        std::cout << "UI 测试全部通过\n";
        return 0;
    }
    std::cerr << failures << " 项测试失败\n";
    return 1;
}
