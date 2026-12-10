#ifndef CORE_REDRAW_SCHEDULER_H
#define CORE_REDRAW_SCHEDULER_H

#include <algorithm>

#include "SDL3/SDL_events.h"

namespace Sorender {

// 按需重绘：空闲时阻塞等待事件，只有收到事件或有改动（请求）时才绘制。
//
// 用法：
//   RedrawScheduler redraw;
//   redraw.request();
//   while (running) {
//       if (!redraw.pump(handleEvent)) continue;
//       draw();
//       redraw.frameDone();
//   }
//
// handleEvent 处理每个事件，并在需要重绘时调用 request()（例如参数改变）。
// 每次请求至少保证接下来的 kSettleFrames 帧会绘制，让界面的悬停、布局等稳定后再停止。
class RedrawScheduler {
public:
    static constexpr int kSettleFrames = 2;

    // 请求在接下来的 frames 帧内绘制。多次请求取较大值，不会累加
    void request(int frames = kSettleFrames) noexcept {
        remaining_ = std::max(remaining_, frames);
    }

    [[nodiscard]] bool pending() const noexcept { return remaining_ > 0; }

    // 完成一帧绘制后调用
    void frameDone() noexcept {
        if (remaining_ > 0) --remaining_;
    }

    // 分发事件，返回本轮是否应该绘制。
    // 有待绘制的帧时只取已到达的事件，不阻塞；否则阻塞直到收到事件，或 timeoutMs 毫秒超时（-1 表示无限等待）。
    template <typename Handler>
    bool pump(Handler &&handler, int timeoutMs = -1) {
        SDL_Event event{};
        if (!pending()) {
            if (!SDL_WaitEventTimeout(&event, timeoutMs)) return false;
            handler(event);
        }
        while (SDL_PollEvent(&event)) handler(event);
        return pending();
    }

private:
    int remaining_ = 0;
};

}  // namespace Sorender

#endif  // CORE_REDRAW_SCHEDULER_H
