#include "game.h"
#include "save.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "font.h"
#include "s4_casepath.h"

namespace fs = std::filesystem;

namespace s4 {

namespace {
Game *g_game = nullptr;

// Thrown into the VM thread to unwind it when the host stops the game.
struct StopVM {};

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

}  // namespace

std::string lowerAscii(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The file in dir whose name matches name ignoring case, or "".
std::string findCaseless(const std::string &dir, const std::string &name) {
    std::string path = dir + "/" + name, out(path.size() + 256, '\0');
    if (s4_casepath_resolve(path.c_str(), out.data(), out.size()) != 1) return {};
    out.resize(std::strlen(out.c_str()));
    return out;
}

Game &game() { return *g_game; }

Game::Game(GameConfig c) : cfg(std::move(c)) { g_game = this; }

Game::~Game() {
    stop();
    if (logFile_) std::fclose(logFile_);
    if (g_game == this) g_game = nullptr;
}

void Game::log(const std::string &s) {
    if (logFile_) {
        std::fprintf(logFile_, "%s\n", s.c_str());
        std::fflush(logFile_);
    } else {
        std::fprintf(stderr, "%s\n", s.c_str());
    }
}

void Game::problem(const std::string &s) {
    {
        std::lock_guard<std::mutex> lock(problemMu_);
        lastProblem_ = s;
    }
    log("problem: " + s);
}

// The ini names the code file and the screen size. Both AliceStart.ini and System40.ini use "Key = value".
Ini readIni(const std::string &root) {
    Ini ini;
    std::string iniPath = findCaseless(root, "AliceStart.ini");
    if (iniPath.empty()) iniPath = findCaseless(root, "System40.ini");
    if (iniPath.empty()) return ini;
    std::ifstream f(iniPath, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        ini[k] = v;
    }
    return ini;
}

std::string codeFile(const std::string &root, const Ini &ini) {
    auto it = ini.find("CodeName");
    std::string path = it != ini.end() ? findCaseless(root, it->second) : std::string();
    if (!path.empty()) return path;
    std::error_code ec;
    for (auto &e : fs::directory_iterator(root, ec))
        if (lowerAscii(e.path().extension().string()) == ".ain") path = e.path().string();
    return path;
}

// Later games (Test Game 56) draw their battles and maps in 3D with SealEngine, which this runtime doesn't run: the
// game stops with a notice where a 3D scene starts (Game::stopAt3D). The game page says so before the player starts.
std::string compatibilityNote(const Ain &ain, const std::string &codeFile) {
    if (lowerAscii(fs::path(codeFile).stem().string()) == "evenicle")
        return "This game can't run yet. It sets up its 3D field as it starts, and VNDegen doesn't run 3D yet, so "
               "it stops before its title.";
    for (auto &lib : ain.libraries)
        if (lib.name == "SealEngine")
            return "The game's 3D scenes, such as its battles and maps, don't run yet. It stops with a message where "
                   "one starts, and saves made before then still load.";
    return {};
}

bool Game::start(std::string &error) {
    if (!cfg.logPath.empty()) logFile_ = std::fopen(cfg.logPath.c_str(), "a");
    HllState::resetAll();
    transEnd();
    if (!cfg.fontsDir.empty()) setFontPackDir(cfg.fontsDir);
    ini = readIni(cfg.root);
    if (ini.count("ViewWidth")) screenW = std::atoi(ini["ViewWidth"].c_str());
    if (ini.count("ViewHeight")) screenH = std::atoi(ini["ViewHeight"].c_str());
    std::string ainPath = codeFile(cfg.root, ini);
    if (ainPath.empty()) { error = "This folder has no System 4 code file (.ain)."; return false; }
    Ain ain;
    std::string err = ain.load(ainPath);
    if (!err.empty()) { error = "The game's code file can't be read: " + err; return false; }

    // Archives: <stem>GA.ald for pictures, WA for sound effects, BA for music.
    std::string stem = fs::path(ainPath).stem().string();
    codeStem_ = stem;
    auto openAld = [&](const char *kind) -> std::unique_ptr<AldArchive> {
        std::string first = findCaseless(cfg.root, stem + kind + "A.ald");
        if (first.empty()) return nullptr;
        return AldArchive::open(first);
    };
    // The game's own font library, such as Rance7Font.fnl.
    {
        std::error_code ec2;
        setGameFontLibrary("");
        for (auto &e : fs::directory_iterator(cfg.root, ec2))
            if (lowerAscii(e.path().extension().string()) == ".fnl") { setGameFontLibrary(e.path().string()); break; }
    }
    cgArchive = openAld("G");
    if (std::string afa = findCaseless(cfg.root, stem + "CG.afa"); !afa.empty()) cgAfa = AfaArchive::open(afa);
    if (std::string afa = findCaseless(cfg.root, stem + "BA.afa"); !afa.empty()) bgmAfa = AfaArchive::open(afa);
    if (std::string afa = findCaseless(cfg.root, stem + "WA.afa"); !afa.empty()) waveAfa = AfaArchive::open(afa);
    waveArchive = openAld("W");
    bgmArchive = openAld("B");

    vm = std::make_unique<VM>(std::move(ain));
    vm->saveDir = cfg.saveDir;
    vm->rootDir = cfg.root;
    if (ini.count("SaveFolder")) vm->saveFolderName = ini["SaveFolder"];
    // Test Game 19's 2009 Sys42VM writes plain GD containers and version 7 resume saves (checked with a PC save
    // made under Wine). Sys43VM (Test Game 46) uses the XOR and version 8, the default.
    if (lowerAscii(ini["MainVM"]) == "sys42vm") vm->saveFormat = {false, 7, 5};
    else if (vm->ain.version != 5) vm->saveFormat.globalLayout = 7;
    // A game whose ini names no VM DLL runs the VM built into its exe. Test Game 56's writes resume saves of version
    // 9 in a GD container without the XOR (checked with a PC save made under Wine).
    if (ini["MainVM"].empty()) {
        vm->saveFormat.resumeVersion = 9;
        vm->saveFormat.xorData = false;
    }
    vm->gameName = ini.count("GameName") ? ini["GameName"] : stem;
    vm->log = [this](const std::string &s) { log(s); };
    // The 3D libraries' per-frame calls are stubs (hll_3d.cpp); any other call starts a 3D scene.
    vm->onUnboundHll = [this](const std::string &lib) {
        if (lib == "SealEngine" || lib == "MarmotModelEngine") stopAt3D();
    };
    vm->timeMs = [this] { return now(); };
    vm->peek = [this] { yieldFrame(); };
    inputLog_ = std::getenv("S4_INPUTLOG") != nullptr;
    if (std::getenv("S4_TRACE")) vm->trace = [this](const std::string &t) { log("call " + t); };
    if (std::getenv("S4_HLLMISSING"))
        for (auto &n : vm->unboundHll()) log("unbound HLL " + n);
    if (std::getenv("S4_HLLTRACE")) vm->hllTrace = [this](const std::string &t) { log("hll " + t); };
    std::error_code ec;
    fs::create_directories(cfg.saveDir, ec);
    frame_.assign(size_t(screenW) * screenH * 4, 0);
    if (!noThread) thread_ = std::thread([this] { vmMain(); });
    return true;
}

void Game::vmMain() {
    {
        std::unique_lock<std::mutex> lock(mu_);
        cv_.wait(lock, [this] { return vmTurn_ || stopping_; });
        if (stopping_) return;
    }
    try {
        vm->start();
        try {
            vm->call(vm->ain.mainFunction, {});
        } catch (const ResumeJump &) {
            // A resume load replaced the VM's state; keep running it, through any later loads.
            for (;;) {
                try {
                    vm->run(0);
                    break;
                } catch (const ResumeJump &) {
                }
            }
        }
        log("main returned");
    } catch (const VMExit &e) {
        log("game ended: " + e.reason);
        if (e.code < 0) problem(e.reason);
    } catch (const StopVM &) {
    } catch (const VMCancelled &) {
    } catch (const std::exception &e) {
        problem(std::string("runtime error: ") + e.what());
    }
    HllState::finishAll();
    std::lock_guard<std::mutex> lock(mu_);
    ended = true;
    vmTurn_ = false;
    cv_.notify_all();
}

void Game::yieldFrame() {
    // Debugging: a function the host asked for runs here, where the game shows a frame.
    std::string call;
    {
        std::lock_guard<std::mutex> lock(mu_);
        call.swap(debugCall_);
    }
    if (!call.empty()) {
        int fn = vm->ain.findFunction(call);
        log("debug call " + std::to_string(fn));
        // Arguments are zero (false, empty); string and struct arguments aren't supported.
        if (fn > 0) vm->call(fn, std::vector<int32_t>(size_t(vm->ain.functions[fn].argc), 0));
    }
    std::unique_lock<std::mutex> lock(mu_);
    vmTurn_ = false;
    yields++;
    cv_.notify_all();
    cv_.wait(lock, [this] { return vmTurn_ || stopping_; });
    if (stopping_) throw StopVM{};
}

bool Game::step(int ms) {
    if (ended) return false;
    if (paused_) return true;
    // A step longer than 100 ms (a hitch, or the app coming back from the background) advances the clock only
    // 100 ms, so the game doesn't jump ahead. That time is lost to anything paced by the real clock, such as a
    // movie's sound, so it is logged with the mixer's timing every 10 s of game time.
    ms = std::max(0, ms);
    if (ms > 100) {
        hitches_++;
        lostMs_ += ms - 100;
        ms = 100;
    }
    clockMs_ += uint32_t(ms) * uint32_t(speed_.load());
    movieClockMs_ += uint32_t(ms);
    if (clockMs_ - timingLoggedAt_ >= 10000) {
        timingLoggedAt_ = clockMs_;
        Audio::Timing t = audio.takeTiming();
        if (hitches_ || t.slow)
            log("timing: " + std::to_string(hitches_) + " steps over 100 ms lost " + std::to_string(lostMs_) +
                " ms; audio renders over half their length " + std::to_string(t.slow) + ", longest " +
                std::to_string(t.longestUs) + " us");
        hitches_ = 0;
        lostMs_ = 0;
    }
    std::unique_lock<std::mutex> lock(mu_);
    vmTurn_ = true;
    cv_.notify_all();
    // The VM runs until it shows a frame or polls. A long load still returns to the host now and then.
    cv_.wait_for(lock, std::chrono::milliseconds(250), [this] { return !vmTurn_; });
    return !ended;
}

void Game::stop() {
    {
        std::lock_guard<std::mutex> lock(mu_);
        stopping_ = true;
        cv_.notify_all();
    }
    if (vm) vm->cancelled = true;
    if (thread_.joinable()) thread_.join();
}

void Game::key(int vk, bool down) {
    if (vk < 0 || vk >= 256) return;
    if (inputLog_)
        log("input: key " + std::to_string(vk) + (down ? " down" : " up") + " at " + std::to_string(mouseX_.load()) + "," +
            std::to_string(mouseY_.load()) + ", clock " + std::to_string(now()));
    keys_[vk] = down;
}
void Game::mouseMove(int x, int y) { mouseX_ = x; mouseY_ = y; }
void Game::wheel(int delta) { wheel_ += delta; }

void Game::present() {
    if (dumpSprites_.exchange(false)) {
        for (auto &[n, sp] : sprites.all())
            if (sp.used)
                log("sprite " + std::to_string(n) + " cg " + std::to_string(sp.cgNumber) + " at " + std::to_string(sp.x) + "," + std::to_string(sp.y) + " size " +
                    std::to_string(sp.width()) + "x" + std::to_string(sp.height()) + " z " + std::to_string(sp.z) +
                    (sp.show ? " shown" : " hidden") + " blend " + std::to_string(sp.blendRate));
    }
    std::vector<uint8_t> f(size_t(screenW) * screenH * 4);
    sprites.compose(f, screenW, screenH, 0, 0);
    std::lock_guard<std::mutex> lock(frameMu_);
    frame_.swap(f);
}

void Game::showFrame(std::vector<uint8_t> f) {
    std::lock_guard<std::mutex> lock(frameMu_);
    frame_.swap(f);
}

void Game::transBegin() {
    transFrom_.assign(size_t(screenW) * screenH * 4, 0);
    sprites.compose(transFrom_, screenW, screenH, 0, 0);
}

void Game::transUpdate(float t) {
    std::vector<uint8_t> now(size_t(screenW) * screenH * 4);
    sprites.compose(now, screenW, screenH, 0, 0);
    if (transFrom_.size() == now.size()) {
        int a = int(std::clamp(t, 0.0f, 1.0f) * 256);
        for (size_t i = 0; i < now.size(); i++) now[i] = uint8_t(transFrom_[i] + ((now[i] - transFrom_[i]) * a >> 8));
    }
    showFrame(std::move(now));
}

void Game::transEnd() { transFrom_.clear(); }

void Game::takeFrame(std::vector<uint8_t> &out, int &w, int &h) {
    std::lock_guard<std::mutex> lock(frameMu_);
    out = frame_;
    w = screenW;
    h = screenH;
}

bool Game::cgExists(int number) const { return cgArchive && cgArchive->find(number); }

bool Game::cgLoad(int number, Image &out) { return cgLoad(number, out, 0); }

bool Game::cgLoad(int number, Image &out, int depth) {
    const ArchiveEntry *e = cgArchive ? cgArchive->find(number) : nullptr;
    if (!e) return false;
    std::vector<uint8_t> d;
    if (!cgArchive->read(*e, d) || !decodeImage(d.data(), d.size(), out)) return false;
    if (out.overBase < 0) return true;
    // A picture drawn over another: its magenta pixels show the base, which may itself be drawn over another.
    Image base;
    bool haveBase = depth < 16 && cgLoad(out.overBase, base, depth + 1) && base.w == out.w && base.h == out.h;
    if (!haveBase) log("CG " + std::to_string(number) + ": base " + std::to_string(out.overBase) + " unusable");
    for (size_t i = 0; i < out.rgba.size(); i += 4) {
        uint8_t *p = &out.rgba[i];
        if (p[0] != 255 || p[1] != 0 || p[2] != 255) continue;
        if (haveBase) std::memcpy(p, &base.rgba[i], 4);
        else p[3] = 0;
    }
    out.hasAlpha = out.hasAlpha || (haveBase && base.hasAlpha) || !haveBase;
    out.overBase = -1;
    return true;
}

template <class Map, class Key, class Load>
std::shared_ptr<const Image> Game::cgCachedIn(Map &cache, const Key &key, Load load) {
    {
        std::lock_guard<std::mutex> lock(cgMu_);
        auto it = cache.find(key);
        if (it != cache.end())
            if (auto p = it->second.lock()) return p;
    }
    auto img = std::make_shared<Image>();
    if (!load(*img)) return nullptr;
    std::lock_guard<std::mutex> lock(cgMu_);
    cache[key] = img;
    cgRecent_.push_back(img);
    if (cgRecent_.size() > 64) cgRecent_.erase(cgRecent_.begin());
    return img;
}

std::shared_ptr<const Image> Game::cgCached(int number) {
    return cgCachedIn(cgCache_, number, [&](Image &img) { return cgLoad(number, img); });
}

const ArchiveEntry *Game::cgFind(const std::string &name, AfaArchive **from) const {
    static const char *const kExts[] = {".qnt", ".png", ".ajp", ".webp", ""};
    auto look = [&](AfaArchive *a) -> const ArchiveEntry * {
        if (!a) return nullptr;
        for (const char *ext : kExts)
            if (const ArchiveEntry *e = a->find(name + ext)) {
                if (from) *from = a;
                return e;
            }
        return nullptr;
    };
    if (const ArchiveEntry *e = look(cgAfa.get())) return e;
    for (auto &a : extraAfa)
        if (const ArchiveEntry *e = look(a.get())) return e;
    return nullptr;
}

bool Game::cgLoadNamed(const std::string &name, Image &out) {
    AfaArchive *a = nullptr;
    const ArchiveEntry *e = cgFind(name, &a);
    std::vector<uint8_t> d;
    if (e) return a->read(*e, d) && decodeImage(d.data(), d.size(), out);
    // A file: "<save>" and a name in the save folder (a save's thumbnail), or a path in the game folder.
    static const std::string kSave = "<save>";
    bool inSave = name.compare(0, kSave.size(), kSave) == 0;
    std::string path = vm ? save::hostPath(*vm, inSave ? name.substr(kSave.size()) : name, inSave) : std::string();
    std::error_code ec;
    if (path.empty() || !fs::is_regular_file(path, ec)) return false;
    std::ifstream f(path, std::ios::binary);
    d.assign(std::istreambuf_iterator<char>(f), {});
    return !d.empty() && decodeImage(d.data(), d.size(), out);
}

std::shared_ptr<const Image> Game::cgCachedNamed(const std::string &name) {
    return cgCachedIn(cgNamedCache_, name, [&](Image &img) { return cgLoadNamed(name, img); });
}

void Game::stopAt3D() {
    // Code that runs while the game is stopped (destructors) can reach the 3D libraries again.
    if (stoppedAt3D_) throw StopVM{};
    stoppedAt3D_ = true;
    problem("the game started a 3D scene (SealEngine), which VNDegen doesn't run");
    std::vector<uint8_t> f;
    int w, h;
    takeFrame(f, w, h);
    if (f.size() != size_t(screenW) * screenH * 4) f.assign(size_t(screenW) * screenH * 4, 0);
    for (size_t i = 0; i < f.size(); i += 4)
        for (int k = 0; k < 3; k++) f[i + size_t(k)] = uint8_t(f[i + size_t(k)] / 4);
    static const char *const kLines[] = {"This part of the game is in 3D, which VNDegen can't show yet.",
                                         "Quit the game, and continue from a save made before this point."};
    TextStyle st;
    st.size = std::max(16, screenH / 24);
    st.edgeWeight = 2;
    Surface text;
    text.create(screenW, screenH, true);
    int lineH = st.size * 3 / 2, y = screenH / 2 - lineH;
    for (const char *line : kLines) {
        drawText(text, (screenW - textWidth(line, st, 0)) / 2, y, line, st, 0);
        y += lineH;
    }
    blit(f.data(), screenW, screenH, 0, 0, text.px.data(), text.w, text.h, true, 255, 0);
    showFrame(std::move(f));
    for (;;) yieldFrame();  // ends with StopVM when the player quits
}

void Game::cgForgetNamed(const std::string &name) {
    std::lock_guard<std::mutex> lock(cgMu_);
    cgNamedCache_.erase(name);
}

}  // namespace s4
