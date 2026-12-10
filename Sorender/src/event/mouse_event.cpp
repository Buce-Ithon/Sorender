#include "event/mouse_event.h"

namespace Sorender::event {

SDL_HitTestResult HitTestCallback(SDL_Window *window, const SDL_Point *area,
                                  void *data) {
    int w, h;
    SDL_GetWindowSize(window, &w, &h);

    if (area->y < resizeBorder) {
        if (area->x < resizeBorder) return SDL_HITTEST_RESIZE_TOPLEFT;
        if (area->x > w - resizeBorder) return SDL_HITTEST_RESIZE_TOPRIGHT;
        return SDL_HITTEST_RESIZE_TOP;
    }
    if (area->y > h - resizeBorder) {
        if (area->x < resizeBorder) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        if (area->x > w - resizeBorder) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        return SDL_HITTEST_RESIZE_BOTTOM;
    }
    if (area->x < resizeBorder) return SDL_HITTEST_RESIZE_LEFT;
    if (area->x > w - resizeBorder) return SDL_HITTEST_RESIZE_RIGHT;

    if (area->y < 40) {
        return SDL_HITTEST_DRAGGABLE;
    }

    return SDL_HITTEST_NORMAL;
}

}  // namespace Sorender::event
