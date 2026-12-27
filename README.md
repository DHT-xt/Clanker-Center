# Clanker Center — UI lab

**A — Native UI** is the primary prototype. Open `A-Native.desktop` or run `./A-Native.sh`. The interface is built in C++23 with custom controls, layout, hit testing and drawing. SDL3 handles input, windows and rendering through its Vulkan backend. FreeType rasterizes the lettering. No Qt or third-party widget toolkit is involved.

**B — RmlUi** is the previous flat design, kept in English for comparison. Open `B-RmlUi.desktop` or run `./B-RmlUi.sh`. Edit `rmlui/dashboard.rcss` and restart B to try a style change without recompiling. A small adapter uses SDL3's built-in PNG loader instead of SDL_image. RmlUi 6.3 is vendored under `vendor/` with its license (https://github.com/mikke89/RmlUi, tag 6.3).

**A now connects to the existing local OpenClaw Gateway.** Conversations and the three recent chats on Overview are live. Actual messages can trigger tools, change files and incur the usual model costs, just as they can in OpenClaw. Projects, tasks, learning and statistics remain examples. B is still entirely offline.

## OpenClaw integration

Open **Conversations** (or a recent chat on Overview), then select a session or use **New chat** for the main agent. Use the mouse wheel over either column to scroll. **Earlier** retrieves another history page. **Latest** returns to the bottom. **Copy reply** copies the latest saved assistant text. Enter sends; Shift+Enter inserts a line break. Drafts live only in memory, separately per session. Stop targets only a run started through this client, never an arbitrary active session. If delivery is uncertain, check the transcript before retrying. Offline history remains visible until exit.

- `gateway/bridge.mjs` runs as a private Node helper using the installed OpenClaw SDK. Tested with OpenClaw 2026.12.18, Gateway protocol 4. The helper uses local loopback only, through the configured port, and never starts or stops the Gateway. It requests operator.read, operator.write, operator.approvals and operator.talk, not admin. Approval access can authorize commands on this computer, so treat this app like the official UI. No token, transcript file or database is copied into this project. Pictures are cached in a private folder under `$XDG_RUNTIME_DIR` and removed on exit. `CLANKER_OPENCLAW_ROOT` may point to a trusted local package root if the default installation paths differ. Node must be on PATH.
- The native UI uses non-blocking SDL subprocess streams with JSON lines. Only explicit actions create chats or send text. No outbound channel delivery (`deliver: false`); no automatic replay of uncertain sends. The selected thread is subscribed through `sessions.messages.subscribe`, refreshed through `chat.history`, and addressed by key and session ID. The roster is filtered to direct local chats in the first 200 sessions and split into the same groups, in the same saved order, as the Control UI (`sessions.groups.list`). Click a group header to collapse it; that state lasts until exit. **+** on a group starts a chat inside it; right-click a chat, or use **Group** in its header, to move it. Creating and renaming groups stays in the Control UI. Tool calls appear as quiet one-line steps (what they are for and the command, path or query), live and in history; long stretches fold to the latest three. Tool output and hidden reasoning are never rendered. Commands can contain private paths, so mind what is on screen when sharing it. Use the official Control UI for model management, approval notes and advanced interactions.
- Your messages sit in a bubble on the right, no wider than the text needs. Everything the agent does until your next message reads as one reply, with the read-aloud button under it.
- Attached and sent images show a thumbnail; videos and GIFs show a still frame made by ffmpeg and open in the system player. Other files show only their name.
- Attach files with **+**, by dropping them on the window or by pasting an image. The Gateway's own size limits apply. If a file cannot be read, nothing is sent.
- Approval requests appear above the message box, with a badge in the sidebar. The card shows the reviewer-safe text from `approval.get`. Long commands must be scrolled to the end before they can be allowed, and a card ignores clicks for its first half second. No key approves anything. Replies render links, bold, inline code, code blocks, headings, lists and quotes; tables and PNG, JPEG or WebP pictures render inline. Click a picture to open it in the system viewer, or another file to save it to Downloads. Pictures linked from other sites stay links, so reading a reply never contacts them. Only http and https links open, in the default browser, and the status line shows the real address on hover. While a run is active the transcript shows an animated claw with the elapsed time, and the session row shows a spinner (`native/activity.inc`, `native/rich_text.inc`). The claw silhouette in `assets/claw/` comes from OpenClaw (MIT).
- `./A-Native.sh --test` and `--frames` keep the demo fixtures and do not load personal data. `node tests/bridge.test.mjs` exercises write operations against a fake transport, `node tests/page.test.mjs` checks the HTML sandbox, and `tests/panel_ui.cpp` drives the side panel end to end with a simulated Gateway (compile it like `tests/chat_ui.cpp`, into `build/check-panel`). `tests/chat_ui.cpp` is a separate UI check: compile with `c++ -std=c++23 -fno-access-control -Icommon -Inative tests/chat_ui.cpp $(pkg-config --libs --cflags sdl3 freetype2 libturbojpeg libwebp) -o build/check-chat`. Create `build/gateway-check` first, with any `sample.jpg`, `sample.webp` and `clip.mp4`, plus an animated skinned `rig.glb`, a Draco `draco.glb` and a truncated `bad.glb` in it. With no arguments it uses fixtures; pass an existing direct WebChat session key with a non-empty transcript to run a read-only integration test. It does not post a prompt.
- **Delete:** right-click a chat or a group header. Both ask first. A chat is archived and then deleted, the same steps the Control UI uses; working chats and the main chat are protected. Deleting a group keeps its chats, which move to Other.
- **3D models:** attached files and existing local paths mentioned in a message (GLB, glTF, BLEND, FBX, OBJ, STL, PLY) open in an interactive viewer. Drag orbits, the wheel zooms after a click, right-drag or Shift-drag pans, a double click resets. GLB up to 64 MB loads by itself; other formats wait for a click, then Blender writes a temporary GLB copy with embedded scripts disabled. The first animation plays, including skinned meshes. Morph targets and Unity materials are not supported. `native/model.hpp` renders offscreen with SDL_GPU on Vulkan; run `native/shaders/build.sh` after editing a shader.
- **Voice:** the microphone dictates into the draft through OpenClaw's configured transcription and never sends by itself. The speaker under a reply reads it with OpenClaw's configured voice; **Read replies aloud** does so for replies to messages sent here. Recording stops after 10 minutes. Esc discards a recording.
- **Side panel:** docks to the right of the chat when there is room; the button at the top right of the chat opens or closes it. **Details** shows the agent's plan (`progressCard.get`), the files this conversation edited, read, mentioned or moved, and the steps of the current turn. Click a step to read its whole command. Moves are only recognized from plain `mv` commands with literal names whose result is really on disk.
- **Documents:** click a file, or the card under a reply, to open it in the panel. Markdown, code, pictures and 3D models are drawn natively and follow changes on disk. Drag the divider to resize. Other types have no preview.
- **HTML preview:** `gateway/page.mjs` runs the page in a new, sandboxed headless Chromium with an empty profile and streams it to the panel; mouse, wheel and keyboard work, sound is muted. The page can read visible files in its own folder and nothing else on disk. It is offline until you press the globe, which reloads it with internet access; from then on a page could send out what it can read in its folder, so allow it only for pages you trust. This computer and the home network stay blocked either way. Links never leave the preview: the address appears below for you to open. Set `CLANKER_CHROMIUM` or `CLANKER_GPU` to change the binary or its graphics flags.
- The first chat version, without groups or links, is in `snapshots/chat-v1.tar.gz`. Restore the pre-integration demo from `snapshots/visions-ui.tar.gz` in a **separate** directory, not on top of active work.

## Try it

- In **A**, use **Switch to Jupiter** / **Switch to PSO** beside search to compare the two looks on the same page. Switching keeps tasks, the chart period and the sidebar state intact. Close any open dialog first. Each launch starts in PSO mode.
- Click **Start review**, **Show answer**, then **Next question**. `Esc` dismisses the dialog or returns to Overview.
- Check tasks, switch the graph between **7 days** and **30 days**, and collapse the sidebar.
- Press `Ctrl+K`, type `Harbor`, then press `Enter`. Keys `1`–`7` switch pages.
- Resize the window. Both apps request Vulkan explicitly and never fall back to OpenGL.

## Build on Linux

Chromium is needed only for HTML previews, Blender only for non-glTF models, and ffmpeg for video previews and voices that do not return WAV. cgltf 1.15 (MIT) is vendored. Use CMake, Ninja, a C++23 compiler, SDL3 3.4+, FreeType, nlohmann_json, libjpeg-turbo, libwebp, pkg-config, a Vulkan driver, and Noto Sans Regular and Bold under `/usr/share/fonts/noto/`. Keep the build folder directly under the project root. The artwork ships with the demos; the Python art generators are not required to run them.

```sh
cmake -S . -B build -GNinja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
./A-Native.sh --test
./B-RmlUi.sh --test
```

For a stand-alone native build without RmlUi, configure with `-DBUILD_REFERENCE=OFF`. Tests need an active display. They use hidden windows, send simulated input, and capture the actual Vulkan output in `previews/`. They are not performance benchmarks. The original Portuguese sources and images are archived in `snapshots/original-ui-pt.tar.gz`.

## Sharp text

`native/sharp.inc` rasterizes lettering, icons and thumbnails at the exact number of physical pixels they cover, including fractional window scales and HiDPI displays. Symbols and emoji fall back to the Noto symbol and colour emoji fonts.

## Versions

This folder is a local Git repository on `main`, with a tag for each milestone and no remote. `build/`, `previews/` and the older `snapshots/` archives are not tracked.

## Native UI art direction — Visions test

The two temporary skins share the same controls and layout. **PSO J318.5-22** uses cut corners, a silver-violet palette, condensed capitals and a geometric wordmark. **Jupiter** uses a luminous aurora, rounded tinted glass, teal and rose details and Noto Serif Medium headings (Noto Sans fallback). The button beside **Start review** or `Space` pauses the stars. Animation stops in dialogs and other sections.

- Poster artwork: NASA/JPL-Caltech, [Visions of the Future](https://www.jpl.nasa.gov/galleries/visions-of-the-future/), PSO J318.5-22 and Jupiter. The supplied PNGs in `assets/visions/` are the sources for the panoramic crops and sidebar lettering. The prototype is not affiliated with NASA.
- `assets/visions/prepare.py` builds the PNGs with Pillow, NumPy and Noto Serif Medium. The generator is not needed to run the app. `native/glass.hpp` draws the faceted or curved surfaces, and `native/ui.cpp` handles the display type, switching control and input isolation. The original gear remains in `assets/eclipse/`.
- The previous Eclipse UI with the black hole and mathematical wave is archived in `snapshots/eclipse.tar.gz`. Extract to a **separate** folder to compare versions. The RmlUi reference design has not changed.
