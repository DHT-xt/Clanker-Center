#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
// SDL 3.4's Vulkan renderer rewrites the same vertex memory every frame but only waits for a frame several
// presents old. The GPU can then read half of one frame and half of the next: a one-frame flash, worst in the
// ASCII style, which sends thousands of characters. Waiting here, before any drawing, removes the overlap.
class FrameSync {
    using Wait = int(SDLCALL *)(void *);
    using GetProc = SDL_FunctionPointer (*)(void *, const char *);
    Wait wait = nullptr;
    void *device = nullptr;

  public:
    explicit FrameSync(SDL_Renderer *r) {
        auto props = SDL_GetRendererProperties(r);
        auto instance = SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_INSTANCE_POINTER, nullptr);
        device = SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_DEVICE_POINTER, nullptr);
        if (auto get = reinterpret_cast<GetProc>(SDL_Vulkan_GetVkGetInstanceProcAddr()); get && instance && device)
            wait = reinterpret_cast<Wait>(get(instance, "vkDeviceWaitIdle"));
    }
    bool ready() const { return wait; }
    void begin() const {
        if (wait) wait(device);
    }
};
