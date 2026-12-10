#ifndef EVENT_MOUSE_EVENT_H
#define EVENT_MOUSE_EVENT_H

#include "SDL3/SDL.h"

namespace Sorender::event {

constexpr int resizeBorder = 8;

SDL_HitTestResult HitTestCallback(SDL_Window *window, const SDL_Point *area,
                                  void *data);

}  // namespace Sorender::event

#endif  // EVENT_MOUSE_EVENT_H
