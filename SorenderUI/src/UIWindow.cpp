#include "SorenderUI/UIWindow.h"

#include <utility>
#include <vector>

#include "SDL3/SDL_video.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

namespace SorenderUI {

namespace {

constexpr const char *kDefaultFont = "C:/Windows/Fonts/msyh.ttc";
constexpr float kDefaultFontSize = 18.0f;

}  // namespace

struct UIWindow::Impl {
    struct Panel {
        std::string title;
        DrawFn draw;
    };

    SDL_Window *host = nullptr;
    SDL_GLContext context = nullptr;
    ImGuiContext *imgui = nullptr;

    std::vector<Panel> panels;
    std::string fontFile = kDefaultFont;
    float fontSize = kDefaultFontSize;
    std::string error;

    bool visible = true;
    bool capturing = false;
    SDL_Keycode toggleKey = SDLK_SLASH;

    void loadFont(ImGuiIO &io) const {
        if (!fontFile.empty() &&
            io.Fonts->AddFontFromFileTTF(fontFile.c_str(), fontSize, nullptr,
                                         io.Fonts->GetGlyphRangesChineseSimplifiedCommon())) {
            return;
        }
        io.Fonts->AddFontDefault();
    }

    void setVisible(bool value) {
        visible = value;
        if (!host) return;
        if (value) {
            SDL_ShowWindow(host);
            SDL_RaiseWindow(host);
        } else {
            SDL_HideWindow(host);
        }
    }

    void drawSettings() {
        ImGui::SetNextWindowSize(ImVec2(320.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("界面");
        if (ImGui::Button("隐藏面板")) setVisible(false);
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", SDL_GetKeyName(toggleKey));
        ImGui::Separator();
        if (capturing) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "请按下新的切换键（Esc 取消）");
            if (ImGui::Button("取消")) capturing = false;
        } else {
            ImGui::Text("切换键：%s", SDL_GetKeyName(toggleKey));
            if (ImGui::Button("设置切换键")) capturing = true;
        }
        ImGui::End();
    }

    void drawFrame() {
        ImGui::DockSpaceOverViewport();
        if (!visible) return;
        drawSettings();
        for (const Panel &panel : panels) {
            ImGui::SetNextWindowSize(ImVec2(360.0f, 420.0f), ImGuiCond_FirstUseEver);
            ImGui::Begin(panel.title.c_str());
            if (panel.draw) panel.draw();
            ImGui::End();
        }
    }

    void shutdown() {
        if (imgui && host && context) {
            SDL_Window *previousWindow = SDL_GL_GetCurrentWindow();
            SDL_GLContext previousContext = SDL_GL_GetCurrentContext();
            SDL_GL_MakeCurrent(host, context);
            ImGui::SetCurrentContext(imgui);
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext(imgui);
            SDL_GL_MakeCurrent(previousWindow, previousContext);
        } else if (imgui) {
            ImGui::DestroyContext(imgui);
        }
        imgui = nullptr;
        if (context) {
            SDL_GL_DestroyContext(context);
            context = nullptr;
        }
        if (host) {
            SDL_DestroyWindow(host);
            host = nullptr;
        }
        panels.clear();
    }
};

UIWindow::UIWindow() : impl_(std::make_unique<Impl>()) {}

UIWindow::~UIWindow() { impl_->shutdown(); }

bool UIWindow::initialize(std::string_view title, int width, int height) {
    Impl &s = *impl_;
    s.shutdown();

    SDL_Window *renderWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext renderContext = SDL_GL_GetCurrentContext();
    if (!renderContext) {
        s.error = "创建控制面板前需要有效的渲染上下文";
        return false;
    }

    // 宿主上下文与渲染上下文使用相同的版本，并共享 GL 对象（面板需要读取着色器程序）
    int major = 3;
    int minor = 3;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minor);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    s.host = SDL_CreateWindow(std::string(title).c_str(), width, height,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (s.host) s.context = SDL_GL_CreateContext(s.host);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    if (!s.context) {
        s.error = SDL_GetError();
        s.shutdown();
        SDL_GL_MakeCurrent(renderWindow, renderContext);
        return false;
    }

    SDL_GL_MakeCurrent(s.host, s.context);
    // 渲染窗口的垂直同步控制帧率，宿主不再等待垂直同步，否则两次等待会使帧率减半
    SDL_GL_SetSwapInterval(0);

    s.imgui = ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable |
                      ImGuiConfigFlags_ViewportsEnable;
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    s.loadFont(io);

    bool ok = ImGui_ImplSDL3_InitForOpenGL(s.host, s.context);
    if (ok) {
        ok = ImGui_ImplOpenGL3_Init("#version 330 core");
        if (!ok) ImGui_ImplSDL3_Shutdown();
    }
    if (!ok) {
        s.error = "ImGui 后端初始化失败";
        ImGui::DestroyContext(s.imgui);
        s.imgui = nullptr;
        s.shutdown();
        SDL_GL_MakeCurrent(renderWindow, renderContext);
        return false;
    }

    SDL_GL_MakeCurrent(renderWindow, renderContext);
    return true;
}

const std::string &UIWindow::getError() const { return impl_->error; }

void UIWindow::setFont(std::string_view fontFile, float size) {
    impl_->fontFile = std::string(fontFile);
    impl_->fontSize = size;
}

void UIWindow::setPosition(int x, int y) {
    if (impl_->host) SDL_SetWindowPosition(impl_->host, x, y);
}

void UIWindow::addPanel(std::string title, DrawFn draw) {
    impl_->panels.push_back({std::move(title), std::move(draw)});
}

void UIWindow::processEvent(const SDL_Event &event) {
    Impl &s = *impl_;
    if (!s.imgui) return;
    ImGui::SetCurrentContext(s.imgui);
    ImGui_ImplSDL3_ProcessEvent(&event);

    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && s.host &&
        event.window.windowID == SDL_GetWindowID(s.host)) {
        s.setVisible(false);  // 关闭宿主只是隐藏面板，不退出程序
        return;
    }
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) return;

    if (s.capturing) {
        s.capturing = false;
        if (event.key.key != SDLK_ESCAPE) s.toggleKey = event.key.key;
        return;
    }
    if (ImGui::GetIO().WantTextInput) return;
    if (event.key.key == s.toggleKey) toggle();
}

void UIWindow::render() {
    Impl &s = *impl_;
    if (!s.imgui) return;

    SDL_Window *previousWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext previousContext = SDL_GL_GetCurrentContext();
    SDL_GL_MakeCurrent(s.host, s.context);
    ImGui::SetCurrentContext(s.imgui);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    s.drawFrame();
    ImGui::Render();

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (s.visible) SDL_GL_SwapWindow(s.host);
    ImGuiIO &io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
    }

    SDL_GL_MakeCurrent(previousWindow, previousContext);
}

void UIWindow::show() { impl_->setVisible(true); }

void UIWindow::hide() { impl_->setVisible(false); }

void UIWindow::toggle() { impl_->setVisible(!impl_->visible); }

bool UIWindow::visible() const { return impl_->visible; }

void UIWindow::setToggleKey(SDL_Keycode key) { impl_->toggleKey = key; }

SDL_Keycode UIWindow::toggleKey() const { return impl_->toggleKey; }

void UIWindow::beginToggleKeyCapture() { impl_->capturing = true; }

bool UIWindow::capturingToggleKey() const { return impl_->capturing; }

bool UIWindow::wantsTextInput() const {
    if (!impl_->imgui) return false;
    return ImGui::GetIO().WantTextInput;
}

Uint32 UIWindow::windowID() const {
    return impl_->host ? SDL_GetWindowID(impl_->host) : 0;
}

}  // namespace SorenderUI
