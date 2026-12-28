// Deterministic, opt-in exercise of Vulkan presentation, private mouse/keyboard and playback.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { std::puts(SDL_GetError()); return 2; }
    auto *win = SDL_CreateWindow("Clanker Vulkan Probe", 480, 320, SDL_WINDOW_VULKAN);
    auto *r = win ? SDL_CreateRenderer(win, "vulkan") : nullptr;
    if (!r) { std::puts(SDL_GetError()); return 3; }
    std::printf("RENDER %s / %s\n", SDL_GetCurrentVideoDriver(), SDL_GetRendererName(r));
    // A probe only: avoid a build-time Vulkan-SDK dependency; read the fixed prefix of VkPhysicalDeviceProperties.
    const auto props = SDL_GetRendererProperties(r);
    using Get = void (*)(void *, void *);
    using Proc = Get (*)(void *, const char *);
    auto proc = reinterpret_cast<Proc>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    auto instance = SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_INSTANCE_POINTER, nullptr);
    auto physical = SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_PHYSICAL_DEVICE_POINTER, nullptr);
    if (!proc || !instance || !physical) return 6;
    auto get = proc(instance, "vkGetPhysicalDeviceProperties");
    if (!get) return 6;
    alignas(16) uint32_t info[1024]{};
    get(physical, info);
    std::printf("GPU %.255s TYPE %u\n", reinterpret_cast<const char *>(info + 5), info[4]);
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 48000};
    auto *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!audio || !SDL_ResumeAudioStreamDevice(audio)) { std::puts(SDL_GetError()); return 4; }
    std::printf("AUDIO %s\n", SDL_GetCurrentAudioDriver());
    std::fflush(stdout);
    Uint8 red = 40, green = 120, blue = 210;
    const auto until = SDL_GetTicks() + 12000;
    bool done = false;
    unsigned frame = 0;
    while (!done && SDL_GetTicks() < until) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_Q)) done = true;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) { red = 220; green = 80; blue = 38; }
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_A) { red = 25; green = 192; blue = 64; }
        }
        if (SDL_GetAudioStreamQueued(audio) < 2 * 4800 * int(sizeof(Sint16))) {
            std::vector<Sint16> samples(2 * 4800);
            // A quiet synthesized test tone; the integration check does not use any recorded audio.
            for (int i = 0; i < 4800; ++i, ++frame)
                samples[i * 2] = samples[i * 2 + 1] = Sint16(std::lround(280 * std::sin(frame * (6.283185307 * 440 / 48000))));
            SDL_PutAudioStreamData(audio, samples.data(), int(samples.size() * sizeof(Sint16)));
        }
        SDL_SetRenderDrawColor(r, red, green, blue, 255);
        SDL_RenderClear(r);
        if (!SDL_RenderPresent(r)) { std::puts(SDL_GetError()); return 5; }
        SDL_Delay(12);
    }
    SDL_DestroyAudioStream(audio);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
