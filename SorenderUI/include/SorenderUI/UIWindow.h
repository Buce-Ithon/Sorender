#ifndef SORENDER_UI_UI_WINDOW_H
#define SORENDER_UI_UI_WINDOW_H

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "SDL3/SDL_events.h"
#include "SDL3/SDL_keycode.h"

namespace SorenderUI {

// 控制面板窗口。
//
// 面板宿主是一个独立的 SDL 窗口，使用 ImGui 的 Docking 与多视口：面板可以停靠在宿主中，
// 也可以拖出宿主，成为系统中独立的窗口。整个界面只有一个 ImGui 上下文。
//
// 与渲染窗口的关系：
//   - 面板的 OpenGL 上下文与渲染窗口共享 GL 对象，因此面板可以读取着色器程序等资源；
//   - initialize 与 render 会临时切换上下文，返回前恢复渲染窗口的上下文；
//   - 所有事件都应传给 processEvent（包括渲染窗口的事件），由它决定是否处理切换键。
//
// 显示切换：
//   - 切换键（默认 '/'）在任何窗口中按下都会显示或隐藏宿主窗口；
//   - 内置的"界面"面板中有按钮切换显示，也可以设置切换键；
//   - 隐藏时仍会推进 ImGui 的帧，浮出的面板窗口会被 ImGui 回收，不会残留。
class UIWindow {
public:
    using DrawFn = std::function<void()>;

    UIWindow();
    ~UIWindow();
    UIWindow(const UIWindow &) = delete;
    UIWindow &operator=(const UIWindow &) = delete;
    UIWindow(UIWindow &&) = delete;
    UIWindow &operator=(UIWindow &&) = delete;

    // 创建宿主窗口与 ImGui 上下文。调用前渲染窗口的 OpenGL 上下文必须是当前上下文。
    // 字体：未调用 setFont 时使用 Windows 的微软雅黑（支持中文），找不到时使用 ImGui 默认字体
    [[nodiscard]] bool initialize(std::string_view title, int width, int height);
    [[nodiscard]] const std::string &getError() const;

    // 必须在 initialize 之前调用
    void setFont(std::string_view fontFile, float size);

    void setPosition(int x, int y);

    // 添加面板。draw 在每帧调用，只需要绘制面板内容（ImGui::Begin/End 由面板完成）
    void addPanel(std::string title, DrawFn draw);

    // 处理一个事件（应用程序应把每个事件都传给它）
    void processEvent(const SDL_Event &event);

    // 绘制一帧：切换到宿主上下文绘制，然后恢复调用前的上下文
    void render();

    void show();
    void hide();
    void toggle();
    [[nodiscard]] bool visible() const;

    void setToggleKey(SDL_Keycode key);
    [[nodiscard]] SDL_Keycode toggleKey() const;

    // 进入按键绑定状态：下一次按下的键成为切换键（Esc 取消）
    void beginToggleKeyCapture();
    [[nodiscard]] bool capturingToggleKey() const;

    // 面板中有文本输入时为 true，此时切换键不生效
    [[nodiscard]] bool wantsTextInput() const;

    [[nodiscard]] Uint32 windowID() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace SorenderUI

#endif  // SORENDER_UI_UI_WINDOW_H
