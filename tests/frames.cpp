// Shows the real interface with a moving pointer three times per style: calmly, then at full speed with the GPU held
// back (as a screen does while it still shows the previous image), without and with FrameSync. tests/frames.mjs
// records what reaches the screen and compares. Magenta frames separate the passes.
// Needs the Vulkan headers (package vulkan-headers), unlike the application.
#include <vulkan/vulkan.h>
#include "frame_sync.hpp"
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <thread>
#define VULKAN_CALLS(X) X(vkGetDeviceQueue) X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) \
    X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdWaitEvents) X(vkCreateEvent) X(vkDestroyEvent) X(vkSetEvent) X(vkQueueSubmit)
// Work submitted after hold() starts only when the time is up.
struct Brake {
    VkDevice device;
    VkQueue queue{};
    VkCommandPool pool{};
    std::vector<VkEvent> events;
    std::vector<std::jthread> timers;
#define X(name) PFN_##name name;
    VULKAN_CALLS(X)
#undef X
    explicit Brake(SDL_Renderer *r) {
        auto props = SDL_GetRendererProperties(r);
        auto instance = VkInstance(SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_INSTANCE_POINTER, nullptr));
        device = VkDevice(SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_DEVICE_POINTER, nullptr));
        const Uint32 family = SDL_GetNumberProperty(props, SDL_PROP_RENDERER_VULKAN_GRAPHICS_QUEUE_FAMILY_INDEX_NUMBER, 0);
        auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
#define X(name) assert(name = reinterpret_cast<PFN_##name>(get(instance, #name)));
        VULKAN_CALLS(X)
#undef X
        vkGetDeviceQueue(device, family, 0, &queue);
        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, family};
        assert(!vkCreateCommandPool(device, &info, nullptr, &pool));
    }
    void hold(int ms) {
        VkEvent event;
        VkEventCreateInfo make{VK_STRUCTURE_TYPE_EVENT_CREATE_INFO, nullptr, 0};
        assert(!vkCreateEvent(device, &make, nullptr, &event));
        VkCommandBuffer buffer;
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        assert(!vkAllocateCommandBuffers(device, &allocate, &buffer));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        assert(!vkBeginCommandBuffer(buffer, &begin));
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
        vkCmdWaitEvents(buffer, 1, &event, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 1, &barrier, 0, nullptr, 0, nullptr);
        assert(!vkEndCommandBuffer(buffer));
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &buffer;
        assert(!vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        events.push_back(event);
        timers.emplace_back([this, event, ms] { SDL_Delay(ms); vkSetEvent(device, event); });
    }
    void release() { // Only while the device is idle.
        timers.clear();
        for (auto e : events) vkDestroyEvent(device, e, nullptr);
        vkDestroyCommandPool(device, pool, nullptr);
    }
};
int main() {
    std::filesystem::current_path(std::filesystem::path(SDL_GetBasePath()).parent_path().parent_path());
    assert(SDL_Init(SDL_INIT_VIDEO));
    constexpr int W = 1876, H = 998;
    auto w = SDL_CreateWindow("Frame check", W, H, SDL_WINDOW_VULKAN); // SDL never presents a hidden window.
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    SDL_SetRenderVSync(r, 0);
    FrameSync sync(r);
    assert(sync.ready());
    Brake brake(r);
    State s;
    s.live = true;
    s.page = 1;
    const float k = H / 900.f;
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    chat.started = chat.online = chat.write = chat.talk = true;
    chat.disabled = false;
    for (auto title : {"Clanker Center", "Glass and light", "Project notes", "C++ study plan", "Vulkan", "Library"}) {
        int i = chat.rows.size();
        chat.rows.push_back({to_string(i), title, "OpenClaw", "main", false, false, Conversations::now() - i * 3700000LL, i < 3 ? "category:Clanker Center" : "ungrouped"});
    }
    chat.sections = {{"category:Clanker Center", "Clanker Center"}, {"ungrouped", "Other"}};
    chat.key = "0", chat.sessionId = "x";
    chat.messages = {{"q", "Hello", true}, {"a", "Hi there. **Bold** and `code`.", false}};
    auto pump = [] { for (SDL_Event e; SDL_PollEvent(&e);) {} }; // The window counts as hidden until its events are read.
    auto paint = [&](int i) {
        view->fixedTick = 1000 + i * 6;
        view->mx = 330 + i * 9, view->my = 240 + i * 58 % 330;
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        SDL_RenderPresent(r);
        pump();
    };
    auto divider = [&] {
        sync.begin();
        SDL_SetRenderDrawColor(r, 255, 0, 255, 255);
        SDL_RenderClear(r);
        SDL_RenderPresent(r);
        sync.begin();
        SDL_Delay(200);
    };
    constexpr int step = 150, run = 8;
    for (int i = 0; i < 5; ++i) pump(), paint(0), SDL_Delay(100);
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        divider();
        for (int i = 0; i < 2; ++i) sync.begin(), paint(i), SDL_Delay(100); // Fill the caches of this style.
        for (int pass = 0; pass < 3; ++pass) {
            divider();
            view->heats.clear();
            view->lightX = 330, view->lightY = 240, view->lightOn = 1, view->spaceTime = 3, view->spaceTick = view->lastFrame = 0;
            const Uint64 start = SDL_GetTicks();
            for (int i = 0; i < run; ++i) {
                if (pass != 1) sync.begin();
                if (pass) brake.hold(std::max<Sint64>(1, Sint64(start) + step * (i + 1) - Sint64(SDL_GetTicks())));
                paint(i);
                if (!pass) sync.begin(), SDL_Delay(step);
            }
            sync.begin();
            SDL_Delay(step);
        }
    }
    divider();
    brake.release();
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: shown");
}
