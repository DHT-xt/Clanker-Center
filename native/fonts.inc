// The lettering of the interface. Noto Sans is always here; Anthropic Sans only where its files are. Included in Native.
// It is not published for download, so nothing is fetched: the files come from the system or from the person.
static constexpr const char *fontNames[] = {"Noto Sans", "Anthropic Sans"};
int fontPick = 0;           // What the person chose
FT_Face noto[2]{}, guest[2]{}; // Regular, bold. face[0..1] point at one of these pairs.
string guestFile;           // Where the regular one was found
inline static std::vector<string> fontsPicked; // Guarded by faceLock
struct FontFile {
    string path;
    int weight = 400;
    bool vary = false; // One file with every weight
};
// A file counts by the name inside it, never by the name of the file.
bool readFont(const string &path, FontFile &out, string *family = nullptr) const {
    FT_Face f{};
    if (FT_New_Face(ft, path.c_str(), 0, &f)) return false;
    const string name = f->family_name ? f->family_name : "";
    if (family) *family = name;
    string plain;
    for (char c : name) if (c != ' ') plain += char(std::tolower((unsigned char)c));
    const bool ours = plain.starts_with("anthropicsans") && !(f->style_flags & FT_STYLE_FLAG_ITALIC) && FT_IS_SCALABLE(f);
    auto *os2 = static_cast<TT_OS2 *>(FT_Get_Sfnt_Table(f, FT_SFNT_OS2));
    out = {path, os2 && os2->usWeightClass ? int(os2->usWeightClass) : f->style_flags & FT_STYLE_FLAG_BOLD ? 700 : 400, bool(FT_HAS_MULTIPLE_MASTERS(f))};
    FT_Done_Face(f);
    return ours;
}
FT_Face openFont(const FontFile &file, int weight) const {
    FT_Face f{};
    if (FT_New_Face(ft, file.path.c_str(), 0, &f)) return nullptr;
    FT_MM_Var *axes{};
    if (file.vary && !FT_Get_MM_Var(f, &axes)) {
        std::vector<FT_Fixed> at;
        for (unsigned i = 0; i < axes->num_axis; ++i)
            at.push_back(axes->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't') ? std::clamp(FT_Fixed(weight) * 65536, axes->axis[i].minimum, axes->axis[i].maximum) : axes->axis[i].def);
        FT_Set_Var_Design_Coordinates(f, at.size(), at.data());
        FT_Done_MM_Var(ft, axes);
    }
    return f;
}
void findGuest() {
    namespace fs = std::filesystem;
    std::vector<FontFile> files;
    auto look = [&](const fs::path &folder, bool all) {
        std::error_code e;
        for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, e), end; !e && it != end; it.increment(e)) {
            const string name = it->path().filename().string();
            if (!all && folded(name).find("anthropic") == string::npos) continue;
            if (FontFile f; it->is_regular_file(e) && readFont(it->path().string(), f)) files.push_back(f);
        }
    };
    if (!s.folder.empty()) look(s.folder + "fonts", true);
    if (const char *home = SDL_getenv("HOME"); home && s.live)
        for (const char *more : {"/.local/share/fonts", "/.fonts"}) look(string(home) + more, false);
    if (s.live)
        for (const char *path : {"/usr/local/share/fonts", "/usr/share/fonts"}) look(path, false);
    for (auto &f : guest) if (f) FT_Done_Face(f), f = nullptr;
    guestFile.clear();
    if (files.empty()) return;
    auto nearest = [&](int weight) {
        return *std::min_element(files.begin(), files.end(), [&](auto &a, auto &b) { return (a.vary ? 0 : std::abs(a.weight - weight)) < (b.vary ? 0 : std::abs(b.weight - weight)); });
    };
    guest[0] = openFont(nearest(400), 400);
    guest[1] = openFont(nearest(700), 700);
    if (!guest[0] || !guest[1]) {
        for (auto &f : guest) if (f) FT_Done_Face(f), f = nullptr;
        return;
    }
    guestFile = nearest(400).path;
}
void useFont() { // Whatever is measured or drawn from here on uses the chosen pair.
    FT_Face *from = fontPick == 1 && guest[0] ? guest : noto;
    face[0] = from[0], face[1] = from[1];
    releaseSized();
    laidOut = -1;
    layoutWidth = 0;
    edited = {};
    s.revision++;
}
void pickFont(int which) {
    if (which == 1 && !guest[0]) return addFonts();
    fontPick = which;
    useFont();
    savePrefs();
}
void addFonts() {
    static constexpr SDL_DialogFileFilter kinds[] = {{"Fonts", "ttf;otf;ttc;woff;woff2"}};
    SDL_ShowOpenFileDialog([](void *, const char *const *files, int) {
        if (std::lock_guard lock(faceLock); files) while (*files) fontsPicked.push_back(*files++);
    }, nullptr, SDL_GetRenderWindow(r), kinds, 1, nullptr, true);
}
void takeFonts(const std::vector<string> &files) { // Copies them beside this app's preferences, outside the project
    if (s.folder.empty()) return say("That file could not be copied"); // Never into the current folder
    string other;
    int taken = 0;
    for (auto &path : files) {
        FontFile f;
        string family;
        if (!readFont(path, f, &family)) {
            other = family.empty() ? "That file is not a font" : "That file is " + family + ", not Anthropic Sans";
            continue;
        }
        SDL_CreateDirectory((s.folder + "fonts").c_str());
        if (SDL_CopyFile(path.c_str(), (s.folder + "fonts/" + path.substr(path.rfind('/') + 1)).c_str())) ++taken;
        else other = "That file could not be copied";
    }
    if (!taken) return say(other.empty() ? "No font was added" : other);
    findGuest();
    if (!guest[0]) return say("Anthropic Sans could not be opened");
    pickFont(1);
    say("Anthropic Sans is in use");
}
void pollFonts() {
    std::vector<string> files;
    if (std::lock_guard lock(faceLock); !fontsPicked.empty()) files.swap(fontsPicked);
    if (!files.empty()) takeFonts(files);
}
