# Clanker Center

![C++23](https://img.shields.io/badge/C%2B%2B23-00599C?logo=cplusplus&logoColor=white)
![SDL3](https://img.shields.io/badge/SDL3-173354)
![Vulkan](https://img.shields.io/badge/Vulkan-A41E22?logo=vulkan&logoColor=white)
![FreeType](https://img.shields.io/badge/FreeType-4A4A55)
![CMake](https://img.shields.io/badge/CMake-064F8C?logo=cmake&logoColor=white)
![Node.js](https://img.shields.io/badge/Node.js-5FA04E?logo=nodedotjs&logoColor=white)
![Python](https://img.shields.io/badge/Python-3776AB?logo=python&logoColor=white)
![OpenClaw](https://img.shields.io/badge/OpenClaw-FF4D4D)
![Linux](https://img.shields.io/badge/Linux-222222?logo=linux&logoColor=white)

A native desktop app for [OpenClaw](https://github.com/openclaw/openclaw): chats, projects, study plans, tasks and Anki in one window.

> **Personal project, still in progress.** It is not ready for general use. Do not clone it unless you know what you are doing.

## Interface

Written from scratch in C++23, with its own controls, layout and drawing. SDL3 handles the window and renders through Vulkan, FreeType draws the text, and there is no Qt or web view behind it. It comes with three themes: **PSO J318.5**, **Jupiter** and **ASCII Void**, whose effects are all made of characters.

## OpenClaw

A small Node.js helper connects the app to the OpenClaw Gateway on the same computer. Conversations, agents, models, approvals and usage are the real ones, so messages can run tools, change files and cost money, just as in OpenClaw itself.

## Install

You need Linux with a Vulkan driver, and OpenClaw installed and running. On Arch:

```sh
sudo pacman -S --needed git base-devel cmake ninja sdl3 freetype2 nlohmann-json libjpeg-turbo libwebp noto-fonts nodejs
git clone https://github.com/DHT-xt/Clanker-Center.git
cd Clanker-Center
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_REFERENCE=OFF
cmake --build build
./A-Native.sh
```

On other distributions, install the same libraries (SDL 3.4 or newer). `./tools/desktop-entries.sh` creates a shortcut to open it with a click.

Optional: Anki for the study cards, Chromium for HTML previews, FFmpeg for videos, Blender for more 3D formats, and bubblewrap with Xvfb to run programs inside the app.

## Credits

Theme artwork: NASA/JPL-Caltech, [Visions of the Future](https://www.jpl.nasa.gov/galleries/visions-of-the-future/). Not affiliated with NASA. The claw icon comes from OpenClaw (MIT).
