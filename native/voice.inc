// Dictation and read-aloud. OpenClaw transcribes and speaks; SDL records and plays. Included in Native.
SDL_AudioStream *microphone = nullptr, *speaker = nullptr;
float micLevel = 0;
Uint64 micStart = 0;
size_t clip = 0; // Next speech file to queue.
std::vector<Uint8> micData;
std::function<SDL_AudioStream *(const SDL_AudioSpec &)> openMicrophone = [](const SDL_AudioSpec &spec) {
    return SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr, nullptr);
};
bool audioReady() {
    if (SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO))
        return true;
    chat.notice = "No audio device is available.";
    return false;
}
void closeMicrophone() {
    if (microphone)
        SDL_DestroyAudioStream(microphone);
    microphone = nullptr;
    micData.clear();
    micLevel = 0;
}
void closeSpeaker() {
    if (speaker)
        SDL_DestroyAudioStream(speaker);
    speaker = nullptr;
    clip = 0;
}
void closeAudio() {
    closeMicrophone();
    closeSpeaker();
}
void stopSpeech() {
    chat.hush();
    closeSpeaker();
}
void readAloud(const string &id) {
    for (auto &m : chat.messages)
        if (m.id == id) {
            if (audioReady())
                chat.speak(id, m.body);
            return;
        }
}
static string base64(const Uint8 *p, size_t n) {
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string out;
    out.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        Uint32 v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        out += t[v >> 18];
        out += t[v >> 12 & 63];
        out += i + 1 < n ? t[v >> 6 & 63] : '=';
        out += i + 2 < n ? t[v & 63] : '=';
    }
    return out;
}
void sendAudio(bool all) {
    const size_t step = std::max(1, chat.dictationRate / 5) * 2; // 200 ms of 16-bit mono
    while (micData.size() >= step || (all && micData.size() >= 2)) {
        size_t n = std::min(step, micData.size() & ~size_t(1));
        chat.request({{"op", "audio"}, {"data", base64(micData.data(), n)}});
        micData.erase(micData.begin(), micData.begin() + n);
    }
}
bool readMicrophone() {
    if (!microphone)
        return false;
    Uint8 data[8192];
    bool any = false;
    for (int n; (n = SDL_GetAudioStreamData(microphone, data, sizeof data)) > 0; any = true) {
        micData.insert(micData.end(), data, data + n);
        double sum = 0;
        auto s = reinterpret_cast<const Sint16 *>(data);
        for (int i = 0; i < n / 2; ++i)
            sum += double(s[i]) * s[i];
        float level = std::clamp(float(std::sqrt(sum / std::max(1, n / 2)) / 32768 * 7), 0.f, 1.f);
        micLevel = std::max(level, micLevel * .8f);
    }
    return any;
}
void stopDictation() {
    if (chat.dictation == Conversations::Writing)
        return;
    if (chat.dictation == Conversations::Starting) // Nothing was recorded yet.
        return cancelDictation();
    if (microphone) {
        SDL_FlushAudioStream(microphone);
        readMicrophone();
        sendAudio(true);
    }
    closeMicrophone();
    chat.dictation = Conversations::Writing;
    micStart = SDL_GetTicks();
    chat.request({{"op", "dictate-stop"}});
}
void cancelDictation() {
    if (chat.dictation == Conversations::Quiet)
        return;
    closeMicrophone();
    chat.dictation = Conversations::Quiet;
    chat.request({{"op", "dictate-cancel"}});
}
bool pollVoice() {
    bool change = false;
    if (chat.dictation == Conversations::Recording) {
        if (!microphone) {
            SDL_AudioSpec spec{SDL_AUDIO_S16LE, 1, chat.dictationRate};
            if (chat.dictationRate < 4000 || !audioReady() || !(microphone = openMicrophone(spec)) ||
                !SDL_ResumeAudioStreamDevice(microphone)) {
                cancelDictation();
                chat.notice = "The microphone could not be opened.";
                return true;
            }
            micStart = SDL_GetTicks();
        }
        change |= readMicrophone();
        sendAudio(false);
        if (SDL_GetTicks() - micStart > 600000)
            stopDictation();
    } else if (microphone)
        closeMicrophone();

    // Read a finished reply to the person's own message once, when they asked for it.
    if (chat.awaitRead && !chat.active && !chat.waiting() && chat.live.empty() && chat.stream.empty() && !chat.messages.empty() &&
        !chat.messages.back().user && !chat.messages.back().body.empty() && chat.submitted.empty()) {
        chat.awaitRead = false;
        if (chat.dictation == Conversations::Quiet) {
            stopSpeech();
            readAloud(chat.messages.back().id);
            change = true;
        }
    }
    if (chat.speechId.empty()) {
        closeSpeaker();
        return change;
    }
    if (clip > chat.speechFiles.size()) // A new reading replaced the previous one.
        closeSpeaker();
    while (clip < chat.speechFiles.size()) {
        SDL_AudioSpec spec{};
        Uint8 *data = nullptr;
        Uint32 size = 0;
        if (SDL_LoadWAV(chat.speechFiles[clip].c_str(), &spec, &data, &size)) {
            if (!speaker) {
                speaker = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
                if (speaker)
                    SDL_ResumeAudioStreamDevice(speaker);
            } else
                SDL_SetAudioStreamFormat(speaker, &spec, nullptr);
            if (speaker)
                SDL_PutAudioStreamData(speaker, data, size);
            SDL_free(data);
        }
        SDL_RemovePath(chat.speechFiles[clip].c_str());
        ++clip;
        change = true;
        if (!speaker) {
            stopSpeech();
            chat.notice = "The speaker could not be opened.";
            return true;
        }
    }
    if (chat.speechDone && clip == chat.speechFiles.size()) {
        if (speaker)
            SDL_FlushAudioStream(speaker);
        if (!speaker || SDL_GetAudioStreamAvailable(speaker) <= 0) {
            chat.speechId.clear();
            change = true;
        }
    }
    return change;
}
string voiceStatus() {
    if (chat.dictation == Conversations::Starting)
        return "Starting the microphone…";
    if (chat.dictation == Conversations::Writing)
        return "Transcribing…";
    return "Listening  " + elapsed(SDL_GetTicks() - micStart) + "   /   Click the microphone to finish, Esc to discard";
}
void micButton(Box b) {
    const bool on = chat.dictation == Conversations::Recording, wait = chat.dictation != Conversations::Quiet && !on;
    bool enabled = chat.talk && (on || chat.dictation == Conversations::Starting || (!wait && chat.sendableDraft()));
    bool hot = enabled && hit(b, ChatMic);
    if (on) {
        int k = 2 + int(micLevel * 9);
        rect({b.x - k, b.y - k, b.w + 2 * k, b.h + 2 * k}, accent, b.w / 2 + k, 70);
    }
    surface(b, 18, on ? Glass::Ice : Glass::Clear, hot, pressed == ChatMic);
    if (wait)
        spinner(b.x + 18, b.y + 18);
    else
        icon(on ? "stop" : "mic", b.x + 9, b.y + 9, 18, on ? ink : enabled ? (hot ? fg : ice) : dim);
}
int autoReadToggle(int right, int cy) { // Returns its width
    string label = chat.autoRead ? "Read replies aloud: on" : "Read replies aloud: off";
    int w = measure(label, 12) + 30;
    Box b{right - w, cy - 11, w, 22};
    bool hot = hit(b, ChatAutoRead);
    icon("speaker", b.x + 4, cy - 7, 14, chat.autoRead || hot ? ice : dim);
    text(label, b.x + 24, cy, 12, chat.autoRead ? ice : hot ? fg : dim);
    return w;
}
void speechButton(const string &id, int x, int cy, Box clipTo) {
    const bool mine = chat.speechId == id, preparing = mine && !speaker;
    if (!chat.online || !chat.write)
        return;
    hitSpeech.push_back(id);
    int action = ChatSpeak + int(hitSpeech.size()) - 1;
    Box b{x, cy - 11, 24, 22};
    bool hot = hit(overlap(b, clipTo), action);
    glow(b, 11, hot, pressed == action);
    if (preparing)
        spinner(x + 12, cy);
    else
        icon(mine ? "stop" : "speaker", x + 5, cy - 7, 14, mine || hot ? fg : dim);
    if (mine)
        text(preparing ? "Preparing voice…" : "Speaking", x + 30, cy, 11, ice);
}
