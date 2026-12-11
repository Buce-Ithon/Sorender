// RedrawScheduler 的测试：请求与消耗、合并、空闲时等待、事件分发（不需要窗口）
#include <chrono>
#include <iostream>
#include <string>

#include "SDL3/SDL.h"
#include "core/RedrawScheduler.h"

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

void pushUserEvent() {
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    SDL_PushEvent(&event);
}

}  // namespace

int main() {
    if (!SDL_Init(SDL_INIT_EVENTS)) {
        std::cerr << "SDL 初始化失败: " << SDL_GetError() << '\n';
        return 1;
    }

    Sorender::RedrawScheduler redraw;
    check(!redraw.pending(), "初始状态不需要绘制");

    redraw.request(3);
    redraw.request(1);  // 多次请求取较大值，不累加
    check(redraw.pending(), "请求后需要绘制");
    redraw.frameDone();
    redraw.frameDone();
    check(redraw.pending(), "取较大值后，消耗两帧仍需绘制一帧");
    redraw.frameDone();
    check(!redraw.pending(), "消耗完所有请求后停止绘制");
    redraw.frameDone();
    check(!redraw.pending(), "多余的 frameDone 不会变为负数");

    redraw.request(1);
    int handled = 0;
    check(redraw.pump([&](const SDL_Event &) { ++handled; }, 0),
          "有待绘制的帧时 pump 直接返回 true");
    check(handled == 0, "没有事件时不调用处理函数");
    redraw.frameDone();

    const auto start = std::chrono::steady_clock::now();
    check(!redraw.pump([&](const SDL_Event &) { ++handled; }, 30),
          "空闲且超时时 pump 返回 false");
    const auto waited = std::chrono::steady_clock::now() - start;
    check(waited >= std::chrono::milliseconds(20), "空闲时确实在等待，而不是忙循环");
    check(handled == 0, "超时时不调用处理函数");

    pushUserEvent();
    check(!redraw.pump([&](const SDL_Event &) { ++handled; }, 1000),
          "事件本身不请求绘制时 pump 返回 false");
    check(handled == 1, "收到的事件交给处理函数");

    pushUserEvent();
    check(redraw.pump([&](const SDL_Event &) { redraw.request(); }, 1000),
          "处理函数请求绘制后 pump 返回 true");
    redraw.frameDone();
    redraw.frameDone();

    pushUserEvent();
    pushUserEvent();
    pushUserEvent();
    handled = 0;
    redraw.pump([&](const SDL_Event &) { ++handled; }, 1000);
    check(handled == 3, "一次 pump 分发队列中的全部事件");

    if (failures == 0) {
        std::cout << "RedrawScheduler 测试全部通过\n";
        SDL_Quit();
        return 0;
    }
    std::cerr << failures << " 项测试失败\n";
    SDL_Quit();
    return 1;
}
