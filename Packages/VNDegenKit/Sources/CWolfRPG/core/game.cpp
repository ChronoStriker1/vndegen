#include "game.h"
#include "game_internal.h"

#include "reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <iterator>
#include <type_traits>

namespace fs = std::filesystem;

namespace wolf {

namespace {
// Wolf compares file names as Windows does: without regard to case, with either slash.
bool sameFileName(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        char x = a[i] == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(a[i])));
        char y = b[i] == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(b[i])));
        if (x != y) return false;
    }
    return true;
}
}  // namespace


Game::Game(fs::path root) : root_(root), files_(root) {
    std::random_device rd;
    std::seed_seq seq{rd(), rd(), rd(), rd()};
    rng_.seed(seq);
}

std::vector<uint8_t> Game::readData(const std::string &path) const {
    auto d = files_.read(path);
    if (!d) throw FormatError(files_.missingReason(path));
    return *d;
}

// The three databases, which games change as they run, as the files have them.
void Game::readDatabases() {
    Encoding enc = gameDat_.encoding;
    udb_ = parseDatabase(readData("BasicData/DataBase.project"), readData("BasicData/DataBase.dat"), enc);
    cdb_ = parseDatabase(readData("BasicData/CDataBase.project"), readData("BasicData/CDataBase.dat"), enc);
    sdb_ = parseDatabase(readData("BasicData/SysDataBase.project"), readData("BasicData/SysDataBase.dat"), enc);
}

bool Game::load(std::string *error) {
    try {
        // Encrypted files are decrypted first (data.h).
        auto basic = [&](const std::string &p, BasicFile kind) {
            auto d = readData(p);
            decryptBasicData(d, kind);
            return d;
        };
        gameDat_ = parseGameDat(basic("BasicData/Game.dat", BasicFile::GameDat));
        commons_ = parseCommonEvents(basic("BasicData/CommonEvent.dat", BasicFile::CommonEvent), &wolf35_);
        readDatabases();
        tilesets_ = parseTilesets(basic("BasicData/TileSetData.dat", BasicFile::Other));
    } catch (const std::exception &e) {
        if (error) *error = e.what();
        return false;
    }
    audio_ = std::make_unique<Audio>(files_, 44100, true, log);
    audio_->setFrameRate(gameDat_.fps());
    if (!soundFont_.empty()) audio_->setSoundFontPath(soundFont_, soundFontFallback_);
    return startNewGame(error);
}

void Game::setSoundFont(std::string path, std::string fallback) {
    soundFont_ = std::move(path);
    soundFontFallback_ = std::move(fallback);
    if (audio_) audio_->setSoundFontPath(soundFont_, soundFontFallback_);
}

// Variables at their starts, the hero at the first start position, and the start map with its music.
bool Game::startNewGame(std::string *error) {
    for (Actor *a : {&hero_, &party_[0], &party_[1], &party_[2], &party_[3], &party_[4]}) {
        a->unit = halfSteps() ? 1 : 2;
        a->tileSquare = gameDat_.squareHitbox();
    }
    auto rows = [&](int type) { return type < int(sdb_.types.size()) ? sdb_.types[type].rows.size() : 0; };
    normal_.assign(std::max<size_t>(rows(SysNormalVarNames), 100), 0);
    for (int i = 0; i < 9; i++) spare_[i].assign(std::max<size_t>(rows(SysSpare1 + i), 100), 0);
    system_.assign(std::max<size_t>(rows(SysSystemVarNames), 200), 0);
    // System variables the standard systems read to lay out their windows: 84 the old screen size code, 115 the
    // engine version times 100 (2.24 for Shift-JIS games and 3.28 for UTF-8 ones, as no Game.dat field is known to
    // hold it), 116 and 117 the screen size, 118 the tile size, and 119 the scale of a 320 by 240 game.
    {
        int w = gameDat_.screenWidth, h = gameDat_.screenHeight;
        system_[84] = w == 320 && h == 240 ? 0 : w == 640 && h == 480 ? 1 : w == 800 && h == 600 ? 2 : -1;
        system_[115] = gameDat_.encoding == Encoding::UTF8 ? 328 : 224;
        system_[116] = w;
        system_[117] = h;
        system_[118] = gameDat_.tileSize();
        system_[119] = w == 320 && h == 240 ? 2 : 1;
    }
    // System variables 1 and 2 place a message's text, and -1 means the default place. The PC's starting value isn't
    // known; -1 keeps the text of a game that never sets them where the runtime always put it, not at the top left.
    system_[1] = system_[2] = -1;
    system_[100] = system_[101] = system_[102] = 100;
    system_[37] = 2;
    system_[61] = -1;
    system_[65] = 255;
    fogScroll_ = {};
    partyTransparent_ = false;
    partyFollows_ = true;
    heroTrail_.fill(0);
    strings_.assign(std::max<size_t>(rows(SysStringVarNames), 100), "");
    systemStrings_.assign(std::max<size_t>(rows(SysSystemStrings), 100), "");
    int maxCommon = 0;
    for (auto &ce : commons_) maxCommon = std::max(maxCommon, ce.id + 1);
    cself_.assign(maxCommon, {});
    cselfStr_.assign(maxCommon, {});

    // The game starts at the first entry of the position list.
    int startMap = dbNumber(sdb_, SysPositions, 0, 0);
    hero_.placeAt(dbNumber(sdb_, SysPositions, 0, 1), dbNumber(sdb_, SysPositions, 0, 2));
    // System strings 10 to 15 name the hero's and the party members' character images.
    if (systemStrings_.size() > 10 && systemStrings_[10].empty()) systemStrings_[10] = gameDat_.startHeroGraphic;
    syncPartyGraphics();
    if (!loadMap(startMap)) {
        if (error) *error = format("cannot load start map %d", startMap);
        return false;
    }
    playMapMusic();
    tintR_.set(100, 0);
    tintG_.set(100, 0);
    tintB_.set(100, 0);
    return true;
}

// Returning to the title starts the game afresh, as the PC engine does: the databases as the files have them, every
// variable and picture cleared, and the start map again. The sound engine stays, since the host's audio thread holds
// it; its sounds stop.
void Game::returnToTitle() {
    pendingTitle_ = false;
    try {
        readDatabases();
    } catch (const std::exception &e) {
        log(std::string("cannot reread the databases: ") + e.what());
    }
    eventSelf_.clear();
    xyNumbered_.clear();
    xyNamed_.clear();
    textEntry_ = {};
    threads_.clear();
    parallel_.clear();
    mapParallel_.clear();
    pictures_.clear();
    events_.clear();
    madeEvents_.clear();
    map_.reset();
    mapId_ = loadedMap_ = -1;
    choice_ = {};
    message_ = {};
    hero_ = {};
    party_ = {};
    cameraX_ = cameraY_ = scrollX_ = scrollY_ = 0;
    moveDuringEvents_ = haltNonPicture_ = scrollLocked_ = false;
    autoKeys_ = autoMouse_ = 0;
    autoKeyCodes_.reset();
    autoWheel_ = 0;
    basicControl_ = {};
    keyboardOff_ = mouseOff_ = false;
    keyCodesOff_.reset();
    shake_ = {};
    mapZoom_ = {100, 100};
    mapZoomX_ = mapZoomY_ = {};
    // The generation keeps counting, so the renderer never takes an old frozen frame for a new transition.
    transition_ = {.generation = transition_.generation + 1};
    transitionFrames_ = 0;
    pendingLoad_.reset();
    loadedPlaySeconds_ = loadedPlayFrames_ = 0;
    frameAtLoad_ = frame_;
    if (audio_) {
        for (SoundKind k : {SoundKind::BGM, SoundKind::BGS}) audio_->stopMusic(k);
        audio_->stopAllSE();
    }
    std::string error;
    if (!startNewGame(&error)) log(error);
}

// ---------------------------------------------------------------------------------------------------------------
// Variables

int32_t Game::dbNumber(const Database &db, int type, int row, int field) const {
    if (type < 0 || type >= int(db.types.size())) return 0;
    auto &t = db.types[type];
    if (row < 0 || row >= int(t.rows.size()) || field < 0 || field >= int(t.fieldKinds.size()) || t.isString(field))
        return 0;
    auto &nums = t.rows[row].numbers;
    size_t slot = t.slot(field);
    return slot < nums.size() ? nums[slot] : 0;
}

std::string Game::dbString(const Database &db, int type, int row, int field) const {
    if (type < 0 || type >= int(db.types.size())) return {};
    auto &t = db.types[type];
    if (row < 0 || row >= int(t.rows.size()) || field < 0 || field >= int(t.fieldKinds.size()) || !t.isString(field))
        return {};
    auto &strs = t.rows[row].strings;
    size_t slot = t.slot(field);
    return slot < strs.size() ? strs[slot] : std::string();
}

std::string Game::systemString(int i) const { return dbString(sdb_, SysSystemStrings, i, 0); }

void Game::setFogSpeeds() {
    if (system_.size() < 64) system_.resize(64);
    system_[62] = dbNumber(sdb_, SysBackgrounds, system_[61], 1);
    system_[63] = dbNumber(sdb_, SysBackgrounds, system_[61], 2);
}

std::optional<Fog> Game::fog() const {
    int number = systemNumber(61);
    if (number < 0) return std::nullopt;
    Fog f;
    f.file = dbString(sdb_, SysBackgrounds, number, 0);
    if (f.file.empty()) return std::nullopt;
    f.linked = dbNumber(sdb_, SysBackgrounds, number, 3) != 0;
    f.blend = systemNumber(64);
    f.opacity = std::clamp(systemNumber(65), 0, 255);
    auto pixels = [](int64_t eighths) { return eighths >= 0 ? eighths / 8 : -((-eighths + 7) / 8); };
    f.scrollX = pixels(fogScroll_[0]);
    f.scrollY = pixels(fogScroll_[1]);
    return f;
}

// Rows of the window images type: 0 the pause icon, 1 the choice window, 2 the choice cursor.
std::string Game::windowSkin() const { return dbString(sdb_, SysWindows, 1, 0); }

std::string Game::cursorSkin() const { return dbString(sdb_, SysWindows, 2, 0); }

std::string Game::pauseIcon() const { return dbString(sdb_, SysWindows, 0, 0); }

int Game::pauseIconFrames() const { return std::max(1, dbNumber(sdb_, SysWindows, 0, 1)); }


std::array<uint8_t, 3> Game::textColor(int i) const {
    if (i <= 0 || i >= int(sdb_.types.size() > SysTextColors ? sdb_.types[SysTextColors].rows.size() : 0))
        return {255, 255, 255};
    return {uint8_t(dbNumber(sdb_, SysTextColors, i, 0)), uint8_t(dbNumber(sdb_, SysTextColors, i, 1)),
            uint8_t(dbNumber(sdb_, SysTextColors, i, 2))};
}

std::string Game::shadowGraphic(const Character &c) const {
    if (!gameDat_.characterShadows() || c.graphic.empty()) return {};
    int number = c.shadow;
    if (&c == &hero_.chara) number = systemNumber(36);
    for (size_t i = 0; i < party_.size(); i++) {
        if (&c != &party_[i].chara) continue;
        number = systemNumber(87 + int(i));
        if (number < 0) number = systemNumber(36);
    }
    return number < 0 ? std::string() : dbString(sdb_, SysShadows, number, 0);
}

int32_t *Game::selfSlot(int32_t id, const Thread &t) {
    if (id >= 15000000 && id < 16000000) {
        int ce = (id - 15000000) / 100;
        if (ce >= int(cself_.size())) return nullptr;
        return &cself_[ce][(id - 15000000) % 100];
    }
    if (id >= 1000000 && id < 1100000) return &eventSelf_[{mapId_, (id - 1000000) / 10}][(id - 1000000) % 10];
    if (t.stack.empty()) return nullptr;
    const Thread::Call &c = t.stack.back();
    if (id >= 1600000 && id < 1600100) {
        if (c.commonEvent < 0 || c.commonEvent >= int(cself_.size())) return nullptr;
        return &cself_[c.commonEvent][id - 1600000];
    }
    if (id >= 1100000 && id < 1100010) {
        if (!c.map || c.mapEvent < 0 || c.mapEvent >= int(c.map->events.size())) return nullptr;
        return &eventSelf_[{c.mapId, c.map->events[c.mapEvent].id}][id - 1100000];
    }
    return nullptr;
}

// 1 X TT DDDD FF: X picks the database (0 user, 1 changeable, 3 system), then type, row and field.
namespace {
template <class Cell>
Cell *dbCell(std::array<Database *, 3> dbs, int32_t id, bool wantString) {
    Database &db = *(id >= 1300000000 ? dbs[2] : id >= 1100000000 ? dbs[1] : dbs[0]);
    int type = (id / 1000000) % 100, row = (id / 100) % 10000, field = id % 100;
    if (type >= int(db.types.size())) return nullptr;
    DatabaseType &dt = db.types[type];
    if (row >= int(dt.rows.size()) || field >= int(dt.fieldKinds.size()) || dt.isString(field) != wantString)
        return nullptr;
    auto &cells = [&]() -> auto & {
        if constexpr (std::is_same_v<Cell, std::string>) return dt.rows[row].strings;
        else return dt.rows[row].numbers;
    }();
    size_t slot = dt.slot(field);
    return slot < cells.size() ? &cells[slot] : nullptr;
}
}  // namespace

int32_t *Game::dbNumberCell(int32_t id) { return dbCell<int32_t>({&udb_, &cdb_, &sdb_}, id, false); }

std::string *Game::dbStringCell(int32_t id) { return dbCell<std::string>({&udb_, &cdb_, &sdb_}, id, true); }

bool Game::isStringVar(int32_t id) const {
    if (id >= 9100000 && id < 9200000 && (id - 9100000) % 10 == 9) return true;
    if (id >= 3000000 && id < 4000000) return true;
    if (id >= 9900000 && id < 10000000) return true;
    if (id >= 1600005 && id < 1600010) return true;
    if (id >= 15000000 && id < 16000000) {
        int s = (id - 15000000) % 100;
        return s >= 5 && s < 10;
    }
    if (id >= 1000000000) {
        const Database &db = id >= 1300000000 ? sdb_ : id >= 1100000000 ? cdb_ : udb_;
        int type = (id / 1000000) % 100;
        return type < int(db.types.size()) && db.types[type].isString(id % 100);
    }
    return false;
}

int32_t Game::value(int32_t v, const Thread &t) {
    if (v < kMillion && v > -kMillion) return v;
    return readVar(v, t);
}

// A system variable, some of which report the engine's state (the manual's system variable list).
int32_t Game::systemNumber(int i) const {
    // 77 to 82 are the local date and time, which games copy into their saves for the save screen.
    if (i >= 77 && i <= 82) {
        std::time_t now = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        const int parts[] = {tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec};
        return parts[i - 77];
    }
    switch (i) {
        // Only while text shows, as the manual says. Choices with no message read 0, so a game that draws its own message
        // window from this keeps it hidden behind a picture menu, as Succubus Prison's title does.
        case 12: return message_.active;
        case 13: return !threads_.empty();
        case 20: return choice_.active ? choice_.cursor : -1;
        case 31: case 32: return gameDat_.fps();
        case 35: return hero_.moving();
        case 111: return 1;  // the window is active: the runtime only steps while the game is in front
    }
    return i >= 0 && i < int(system_.size()) ? system_[i] : 0;
}

// The character a variable address names: 9100000 + 10 * Y + X a map event, 9180000 + 10 * Y + X the hero (0) or a party
// member, and 9190000 + X this event.
Actor *Game::actorAtAddress(int32_t id, const Thread &t) {
    if (id < 9100000 || id >= 9200000) return nullptr;
    if (id >= 9190000) return actorFor(-1, t);
    if (id >= 9180000) {
        int member = (id - 9180000) / 10;
        return member == 0 ? &hero_ : member <= int(party_.size()) ? &party_[member - 1] : nullptr;
    }
    return actorFor((id - 9100000) / 10, t);
}

int32_t Game::readVar(int32_t id, const Thread &t) {
    // A number read from a string variable is the number its text starts with (Two Beasts keeps labels this way).
    if (isStringVar(id)) {
        long long n = std::strtoll(readStr(id, t).c_str(), nullptr, 10);
        return int32_t(std::clamp<long long>(n, INT32_MIN, INT32_MAX));
    }
    if (id >= 2000000 && id < 2100000) return id - 2000000 < int(normal_.size()) ? normal_[id - 2000000] : 0;
    if (id >= 2100000 && id < 3000000) {
        int bank = (id - 2100000) / 100000, i = (id - 2100000) % 100000;
        return i < int(spare_[bank].size()) ? spare_[bank][i] : 0;
    }
    if (id >= 8000000 && id < 9000000) {
        int range = id - 8000000;
        return std::uniform_int_distribution<int>(0, std::max(0, range))(rng_);
    }
    if (id >= 9000000 && id < 9100000) return systemNumber(id - 9000000);
    if (id >= 1000000000) {
        const Database &db = id >= 1300000000 ? sdb_ : id >= 1100000000 ? cdb_ : udb_;
        // 1 X TT DDDD FF: X picks the database, then type, row and field.
        int type = (id / 1000000) % 100;
        int row = (id / 100) % 10000;
        int field = id % 100;
        return dbNumber(db, type, row, field);
    }
    if (int32_t *s = selfSlot(id, t)) return *s;
    if (Actor *a = actorAtAddress(id, t)) {
        // The fields of a character's address (the manual's variable list): tile, half tile, height, shadow, direction.
        switch ((id - 9100000) % 10) {
            case 0: return a->tx();
            case 1: return a->ty();
            case 2: return a->px;
            case 3: return a->py;
            case 4: return a->chara.lift;
            case 5: return a->chara.shadow;
            case 6: return a->chara.direction;
            default: return 0;
        }
    }
    return id;
}

void Game::writeVar(int32_t id, int32_t v, const Thread &t) {
    if (id >= 2000000 && id < 2100000) {
        size_t i = id - 2000000;
        if (i >= normal_.size()) normal_.resize(i + 1);
        normal_[i] = v;
        return;
    }
    if (id >= 2100000 && id < 3000000) {
        int bank = (id - 2100000) / 100000;
        size_t i = (id - 2100000) % 100000;
        if (i >= spare_[bank].size()) spare_[bank].resize(i + 1);
        spare_[bank][i] = v;
        return;
    }
    if (Actor *a = actorAtAddress(id, t)) {
        // Writing a position moves the character there at once. The PC engine walks it at its speed.
        switch ((id - 9100000) % 10) {
            case 0: a->placeHalf(v * 2, a->py); break;
            case 1: a->placeHalf(a->px, v * 2); break;
            case 2: halfSteps() ? a->placeHalf(v, a->py) : a->placeAt(v / 2, a->ty()); break;
            case 3: halfSteps() ? a->placeHalf(a->px, v) : a->placeAt(a->tx(), v / 2); break;
            case 4: a->chara.lift = v; break;
            case 5: a->chara.shadow = v; break;
            case 6: a->chara.direction = v; break;
            default: break;
        }
        return;
    }
    if (id >= 9000000 && id < 9100000) {
        size_t i = id - 9000000;
        if (i >= system_.size()) system_.resize(i + 1);
        system_[i] = v;
        if (i == 37) gatherParty();
        if (i == 61) setFogSpeeds();
        return;
    }
    if (int32_t *s = selfSlot(id, t)) {
        *s = v;
        return;
    }
    if (id >= 1000000000) {
        if (int32_t *cell = dbNumberCell(id)) *cell = v;
        return;
    }
    log(format("write to unsupported variable %d", id));
}

std::string Game::readStr(int32_t id, const Thread &t) const {
    // Field 9 of a character's address is its image file.
    if (id >= 9100000 && id < 9200000 && (id - 9100000) % 10 == 9) {
        const Actor *a = const_cast<Game *>(this)->actorAtAddress(id, t);
        return a ? a->chara.graphic : "";
    }
    if (id >= 3000000 && id < 4000000) return id - 3000000 < int(strings_.size()) ? strings_[id - 3000000] : "";
    if (id >= 9900000 && id < 10000000)
        return id - 9900000 < int(systemStrings_.size()) ? systemStrings_[id - 9900000] : "";
    if (id >= 1600000 && id < 1600100) {
        int ce = t.stack.empty() ? -1 : t.stack.back().commonEvent;
        if (ce >= 0 && ce < int(cselfStr_.size())) return cselfStr_[ce][id - 1600000];
    }
    if (id >= 15000000 && id < 16000000) {
        int ce = (id - 15000000) / 100;
        if (ce < int(cselfStr_.size())) return cselfStr_[ce][(id - 15000000) % 100];
    }
    if (id >= 1000000000) {
        const Database &db = id >= 1300000000 ? sdb_ : id >= 1100000000 ? cdb_ : udb_;
        return dbString(db, (id / 1000000) % 100, (id / 100) % 10000, id % 100);
    }
    return {};
}

void Game::writeStr(int32_t id, const std::string &s, const Thread &t) {
    if (id >= 9100000 && id < 9200000 && (id - 9100000) % 10 == 9) {
        if (Actor *a = actorAtAddress(id, t)) a->chara.graphic = s;
        return;
    }
    if (id >= 3000000 && id < 4000000) {
        size_t i = id - 3000000;
        if (i >= strings_.size()) strings_.resize(i + 1);
        strings_[i] = s;
        return;
    }
    if (id >= 9900000 && id < 10000000) {
        size_t i = id - 9900000;
        if (i >= systemStrings_.size()) systemStrings_.resize(i + 1);
        systemStrings_[i] = s;
        if (i >= 10 && i <= 15) syncPartyGraphics();
        return;
    }
    if (id >= 1600000 && id < 1600100) {
        int ce = t.stack.empty() ? -1 : t.stack.back().commonEvent;
        if (ce >= 0 && ce < int(cselfStr_.size())) {
            cselfStr_[ce][id - 1600000] = s;
            return;
        }
    }
    if (id >= 15000000 && id < 16000000) {
        int ce = (id - 15000000) / 100;
        if (ce < int(cselfStr_.size())) cselfStr_[ce][(id - 15000000) % 100] = s;
        return;
    }
    if (id >= 1000000000) {
        if (std::string *cell = dbStringCell(id)) *cell = s;
        return;
    }
    log(format("write to unsupported string variable %d", id));
}

std::string Game::expandText(const std::string &text, const Thread *t) const {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] != '\\') {
            out += text[i];
            continue;
        }
        auto code = [&](const char *name) {
            size_t n = std::strlen(name);
            return text.compare(i + 1, n, name) == 0 && i + 1 + n < text.size() && text[i + 1 + n] == '[';
        };
        // The text between the bracket at `open` and its partner, with codes inside expanded first, as in
        // \udb[0:\cself[0]:0]. Sets close to the partner bracket, or npos when there is none.
        size_t close = 0;
        auto argument = [&](size_t open) {
            int depth = 0;
            for (close = open; close < text.size(); close++) {
                if (text[close] == '[') depth++;
                else if (text[close] == ']' && --depth == 0) return expandText(text.substr(open + 1, close - open - 1), t);
            }
            close = std::string::npos;
            return std::string();
        };
        auto number = [&](size_t open) { return std::atoi(argument(open).c_str()); };
        if (code("cdb") || code("udb") || code("sdb")) {
            // \cdb[type:row:field], and the same for the user and system databases: the cell's text or number.
            std::string arg = argument(i + 4);
            if (close == std::string::npos) break;
            int type = 0, row = 0, field = 0;
            std::sscanf(arg.c_str(), "%d:%d:%d", &type, &row, &field);
            const Database &db = text[i + 1] == 'c' ? cdb_ : text[i + 1] == 'u' ? udb_ : sdb_;
            bool isString = type >= 0 && type < int(db.types.size()) && db.types[type].isString(field);
            out += isString ? dbString(db, type, row, field) : std::to_string(dbNumber(db, type, row, field));
            i = close;
        } else if (code("self")) {
            int n = number(i + 5);
            Thread copy = t ? *t : Thread{};
            if (t && !copy.stack.empty())
                out += std::to_string(const_cast<Game *>(this)->readVar(1100000 + n, copy));
            i = close;
        } else if (code("cself")) {
            int n = number(i + 6);
            int ce = t && !t->stack.empty() ? t->stack.back().commonEvent : -1;
            if (ce >= 0 && ce < int(cselfStr_.size()) && ce < int(cself_.size()) && n >= 0 && n < 100)
                out += (n >= 5 && n < 10) ? cselfStr_[ce][n] : std::to_string(cself_[ce][n]);
            i = close;
        } else if (code("v")) {
            int n = number(i + 2);
            if (n >= 0 && n < int(normal_.size())) out += std::to_string(normal_[n]);
            i = close;
        } else if (i + 3 < text.size() && text[i + 1] == 'v' && text[i + 2] >= '1' && text[i + 2] <= '9' && text[i + 3] == '[') {
            int n = number(i + 3);
            Thread copy = t ? *t : Thread{};
            if (n >= 0 && n < 100000)
                out += std::to_string(const_cast<Game *>(this)->readVar(2100000 + (text[i + 2] - '1') * 100000 + n, copy));
            i = close;
        } else if (code("s")) {
            int n = number(i + 2);
            if (n >= 0 && n < int(strings_.size())) out += strings_[n];
            i = close;
        } else if (code("sys")) {
            int n = number(i + 4);
            if (n >= 0 && n < int(system_.size())) out += std::to_string(systemNumber(n));
            i = close;
        } else if (code("sysS")) {
            int n = number(i + 5);
            if (n >= 0 && n < int(systemStrings_.size())) out += systemStrings_[n];
            i = close;
        } else {
            out += text[i];
        }
        if (close == std::string::npos) break;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Maps

bool Game::loadMap(int id) {
    std::string file = dbString(sdb_, SysMaps, id, 0);
    auto data = files_.read(file);
    if (!data) {
        log("missing map file " + file);
        return false;
    }
    try {
        map_ = std::make_shared<Map>(parseMap(*data));
    } catch (const std::exception &e) {
        log("map " + file + ": " + e.what());
        return false;
    }
    mapId_ = id;
    // Waits on the old map's events end with them.
    auto dropMapWait = [&](Thread &t) {
        if (t.waitingRoute && t.waitingRoute != &hero_ && (t.waitingRoute < &party_.front() || t.waitingRoute > &party_.back()))
            t.waitingRoute = nullptr;
    };
    for (auto &t : threads_) dropMapWait(t);
    for (auto *list : {&parallel_, &mapParallel_})
        for (auto &t : *list) dropMapWait(t);
    events_.clear();
    eventNames_.clear();
    for (auto &ev : map_->events) {
        MapEventState s;
        s.data = &ev;
        s.actor.placeAt(ev.x, ev.y);
        s.actor.chara.visible = false;
        events_.push_back(s);
    }
    mapParallel_.clear();
    refreshPages();
    placeEventsOnEntry();
    playMapMusic();
    return true;
}

int Game::activePage(const MapEventState &e, const Thread &ctx) {
    if (e.erased) return -1;
    for (int p = int(e.data->pages.size()) - 1; p >= 0; p--) {
        auto &pg = e.data->pages[p];
        bool ok = true;
        for (int i = 0; i < 4 && ok; i++) {
            int op = pg.condOps[i] >> 4, enabled = pg.condOps[i] & 0x0F;
            if (!enabled) continue;
            // A page condition on 1000000 to 1000009 is the event's own self variable, as 1100000 to 1100009 is:
            // Test Game 52's opening sets its self variable 0 and its next page waits on 1000000.
            int32_t var = pg.condVars[i];
            if (var >= 1000000 && var < 1000010) var += 100000;
            ok = compare(readVar(var, ctx), pg.condValues[i], op);
        }
        if (ok) return p;
    }
    return -1;
}

int firstAutorun(const std::deque<MapEventState> &events) {
    for (size_t i = 0; i < events.size(); i++) {
        auto &e = events[i];
        if (e.page < 0) continue;
        auto &pg = e.data->pages[e.page];
        if (pg.trigger == 1 && pg.commands.size() > 1) return int(i);
    }
    return -1;
}

void Game::refreshPages() {
    for (size_t i = 0; i < events_.size(); i++) {
        Thread ctx;
        ctx.stack.push_back({nullptr, 0, -1, int(i), 0, map_, mapId_});
        int page = activePage(events_[i], ctx);
        if (page != events_[i].page) {
            auto &e = events_[i];
            e.page = page;
            e.pageChanged = true;
            Actor &a = e.actor;
            Character &c = a.chara;
            c.visible = page >= 0;
            a.route = nullptr;
            if (page >= 0) {
                const MapPage &pg = e.data->pages[page];
                a.speed = pg.moveSpeed;
                a.frequency = pg.moveFrequency;
                a.animSpeed = pg.animSpeed;
                // Page option bits: 0x01 idle animation, 0x02 walk animation, 0x04 fixed direction, 0x08 through,
                // 0x10 drawn above.
                a.idleAnimation = pg.flags & 0x01;
                a.walkAnimation = pg.flags & 0x02;
                a.fixedDirection = pg.flags & 0x04;
                a.through = pg.flags & 0x08;
                c.above = pg.flags & 0x10;
                a.square = a.tileSquare = pg.flags & 0x20;
                if (pg.moveType == 1 && !pg.route.steps.empty()) {
                    a.route = std::shared_ptr<const MoveRoute>(map_, &pg.route);
                    a.routeStep = 0;
                    a.routeFromCommand = false;
                }
                // A page drawn as a map tile names no image, or (in Wolf RPG Editor 3.5) the map's own tileset image;
                // tile 0 draws nothing.
                bool tileImage = !pg.graphic.empty() && map_->tileset >= 0 && map_->tileset < int(tilesets_.size()) &&
                                 sameFileName(pg.graphic, tilesets_[map_->tileset].baseFile);
                c.graphic = tileImage ? std::string() : pg.graphic;
                c.chip = (pg.graphic.empty() || tileImage) && pg.chip > 0 ? pg.chip : -1;
                c.direction = validDirection(pg.direction);
                c.pattern = pg.frame;
                c.opacity = pg.opacity;
                c.blend = pg.blend;
                c.shadow = pg.shadow;
            }
        }
    }
}

void Game::startPage(int eventIndex, Thread &t) {
    auto &e = events_[eventIndex];
    t.stack.push_back({&e.data->pages[e.page].commands, 0, -1, eventIndex, 0, map_, mapId_});
}

bool Game::commonConditionMet(const CommonEvent &ce) {
    Thread ctx;
    ctx.stack.push_back({nullptr, 0, ce.id, -1});
    return compare(readVar(ce.conditionVariable, ctx), ce.conditionValue, ce.conditionOperator);
}

// ---------------------------------------------------------------------------------------------------------------
// Frame

void Game::applyVolumes() {
    if (!audio_ || system_.size() <= 102) return;
    for (int i = 0; i < 3; i++) {
        if (appliedVolumes_[i] == system_[100 + i]) continue;
        appliedVolumes_[i] = system_[100 + i];
        audio_->setMasterVolume(SoundKind(i), float(appliedVolumes_[i]) / 100);
    }
}

void Game::update(const Input &input) {
    gatherInput(input);
    updateTextEntry();
    frame_++;
    // A load requested last frame takes effect before anything runs (savestate.cpp).
    if (pendingLoad_) applyPendingLoad();
    if (pendingTitle_) returnToTitle();
    // System variables 28 and 29 count frames and seconds of play; saves keep them and clocks in games read them.
    if (system_.size() > 29) {
        system_[28]++;
        if (system_[28] % gameDat_.fps() == 0) system_[29]++;
    }
    applyVolumes();
    fogScroll_[0] += systemNumber(62);
    fogScroll_[1] += systemNumber(63);

    // System variable 73 lets a click work the game's messages and choices.
    bool mouseText = (system_.size() > 73 && system_[73] == 1) || (input_.touched && (input_.mousePressed & MouseLeft));
    // Choices take the keys while they are open.
    if (choice_.active && !choice_.visible.empty()) {
        int n = int(choice_.visible.size());
        if (input_.pressed & KeyDown) choice_.cursor = (choice_.cursor + 1) % n;
        if (input_.pressed & KeyUp) choice_.cursor = (choice_.cursor + n - 1) % n;
        bool click = false;
        if (mouseText && choiceBox_.lineH > 0 && mouseX_ >= choiceBox_.x && mouseX_ < choiceBox_.x + choiceBox_.w &&
            mouseY_ >= choiceBox_.y && mouseY_ < choiceBox_.y + choiceBox_.lineH * n) {
            int under = int((mouseY_ - choiceBox_.y) / choiceBox_.lineH);
            if (mouseX_ != lastMouseX_ || mouseY_ != lastMouseY_ || (input_.mousePressed & MouseLeft)) choice_.cursor = under;
            click = input_.mousePressed & MouseLeft;
        }
        if ((input_.pressed & KeyConfirm) || click) {
            choice_.result = choice_.visible[choice_.cursor] + 1;
            choice_.active = false;
        } else if (((input_.pressed & KeyCancel) || (mouseText && (input_.mousePressed & MouseRight))) && choice_.cancelCase >= 0) {
            choice_.result = choice_.cancelCase;
            choice_.active = false;
        }
        input_.pressed &= ~(KeyConfirm | KeyCancel);
        if (!choice_.active && message_.heldForChoice) message_.active = false;
    }
    // Messages type one character a frame. The first confirm shows the rest at once, the next closes the window.
    if (message_.active) {
        bool advance = (input_.pressed & (KeyConfirm | KeyCancel)) || (mouseText && (input_.mousePressed & MouseLeft));
        if (message_.heldForChoice) {
            message_.shown = std::min(message_.shown + 1, message_.total);
        } else if (message_.shown < message_.total) {
            if (advance) message_.shown = message_.total;
            else message_.shown++;
            for (auto [from, to] : message_.instantRanges)
                if (message_.shown >= from && message_.shown < to) message_.shown = to;
            if (message_.shown == message_.total && message_.autoClose) message_.active = false;
        } else if (advance || message_.autoClose) {
            message_.active = false;
        }
        // The press that finishes or closes a message is used up, so it doesn't also talk to the event in front.
        input_.pressed &= ~(KeyConfirm | KeyCancel);
    }

    if (threads_.empty()) {
        if (int i = firstAutorun(events_); i >= 0) {
            Thread t;
            startPage(i, t);
            threads_.push_back(std::move(t));
        }
    }
    // An event that starts on touching the hero also starts while the hero stands on it. The manual's specification
    // page has touch events checked every frame with the autorun ones, so a hero placed onto such an event starts it.
    if (threads_.empty() && !hero_.moving()) {
        if (halfSteps()) touchHalf(4, 0, 0, true, true);
        else eventAt(hero_.tx(), hero_.ty(), 4, true);
    }
    if (threads_.empty()) {
        for (auto &ce : commons_) {
            if (ce.runCondition == 1 && ce.commands.size() > 1 && commonConditionMet(ce)) {
                Thread t;
                t.stack.push_back({&ce.commands, 0, ce.id, -1});
                threads_.push_back(std::move(t));
                break;
            }
        }
    }

    // Parallel common events run every frame while their condition holds, beside any other event, and stop where they
    // are once it doesn't (the manual's common event settings). Run condition 3, parallel always, ignores its condition.
    bool hadThread = !threads_.empty();
    if (parallel_.size() != commons_.size()) parallel_.resize(commons_.size());
    for (size_t i = 0; i < commons_.size(); i++) {
        auto &ce = commons_[i];
        if (ce.runCondition < 2 || ce.commands.size() <= 1) continue;
        Thread &t = parallel_[i];
        if (ce.runCondition != 3 && !commonConditionMet(ce)) {
            t = Thread{};
            continue;
        }
        if (t.done()) {
            t = Thread{};
            t.stack.push_back({&ce.commands, 0, ce.id, -1});
        }
        run(t);
    }

    // Parallel map event pages.
    // A hidden code can add events while parallel ones run.
    if (mapParallel_.size() != events_.size()) mapParallel_.resize(events_.size());
    // An event added while these run starts on the next frame.
    for (size_t i = 0, count = mapParallel_.size(); i < count; i++) {
        auto &e = events_[i];
        if (e.page < 0 || e.data->pages[e.page].trigger != 2) continue;
        Thread &t = mapParallel_[i];
        // An event whose page changed, even away and back, runs its page's script from the start: here between frames
        // rather than in refreshPages, which can run while this script does.
        if (t.done() || e.pageChanged) {
            t = Thread{};
            startPage(int(i), t);
            e.pageChanged = false;
        }
        run(t);
        if (mapId_ != loadedMap_) break;  // the event moved the hero to another map
    }

    if (hadThread && !threads_.empty()) {
        run(threads_.front());
        if (!threads_.empty() && threads_.front().done()) {
            threads_.erase(threads_.begin());
            refreshPages();
        }
    }
    loadedMap_ = mapId_;

    updateCharacters();

    updatePictures();
    if (shake_.frames > 0) {
        shake_.frames--;
        shake_.offset = shake_.frames ? std::sin(frame_ * 0.3 * shake_.speed) * shake_.power * 2 : 0;
    }
    if (transition_.frames > 0 && ++transition_.elapsed >= transition_.frames) transition_.frames = 0;
    tintR_.step();
    tintG_.step();
    tintB_.step();
    for (Tween *z : {&mapZoom_, &mapZoomX_, &mapZoomY_}) z->step();
    updateCamera();
}

void stepAutoPattern(Picture &p) {
    if (!p.autoPatternMode || ++p.autoTimer < p.autoInterval) return;
    p.autoTimer = 0;
    int next = p.autoPattern + p.autoDir;
    int lo = std::min(p.autoFrom, p.autoTo), hi = std::max(p.autoFrom, p.autoTo);
    if (next < lo || next > hi) {
        if (p.autoPatternMode == 1) {
            p.autoPatternMode = 0;
            p.pattern = p.autoPattern;
            return;
        }
        if (p.autoPatternMode == 2) next = p.autoFrom;
        else {
            p.autoDir = -p.autoDir;
            next = p.autoPattern + p.autoDir;
        }
    }
    p.autoPattern = next;
}

bool stepPicture(Picture &p, uint64_t frame) {
    bool changing = false;
    auto step = [&](Tween &tw) {
        tw.step();
        changing |= tw.running();
    };
    for (Tween *tw : {&p.x, &p.y, &p.opacity, &p.zoomX, &p.zoomY, &p.angle, &p.r, &p.g, &p.b, &p.effectZoom, &p.effectZoomX,
                      &p.effectZoomY})
        step(*tw);
    for (Tween &tw : p.corners) step(tw);
    for (Tween *tw : {&p.fixZoomX, &p.fixZoomY, &p.fixAngle, &p.fixOpacity}) step(*tw);
    stepAutoPattern(p);
    if (p.shakeFrames > 0) {
        p.shakeFrames--;
        p.shakeOffset = p.shakeFrames ? std::sin(frame * 0.3 * std::max(1, p.shakeSpeed)) * p.shakePower : 0;
    }
    if (p.flickerFrames > 0) p.flickerFrames--;
    if (p.flashLeft > 0) p.flashLeft--;
    if (p.blinkLeft > 0) p.blinkLeft--;
    return changing || p.autoPatternMode || p.shakeFrames > 0 || p.flickerFrames > 0 || p.flashLeft > 0 || p.blinkLeft > 0;
}

namespace {

void setMember(std::vector<int> &sorted, int number, bool member) {
    auto at = std::lower_bound(sorted.begin(), sorted.end(), number);
    bool found = at != sorted.end() && *at == number;
    if (member && !found) sorted.insert(at, number);
    else if (!member && found) sorted.erase(at);
}

}  // namespace

void PictureMap::touch(int number) {
    if (touched_.empty() || touched_.back() != number) touched_.push_back(number);
}

PictureMap::Map::iterator PictureMap::find(int number) {
    auto it = map_.find(number);
    if (it != map_.end()) touch(number);
    return it;
}

Picture &PictureMap::operator[](int number) {
    auto [it, added] = map_.try_emplace(number);
    if (added) membership_++;
    touch(number);
    return it->second;
}

void PictureMap::erase(Map::iterator it) {
    touch(it->first);
    map_.erase(it);
    membership_++;
}

void PictureMap::clear() {
    map_.clear();
    touched_.clear();
    changing_.clear();
    screenshots_.clear();
    membership_++;
}

void PictureMap::step(uint64_t frame) {
    if (!touched_.empty()) {
        std::sort(touched_.begin(), touched_.end());
        touched_.erase(std::unique(touched_.begin(), touched_.end()), touched_.end());
        for (int number : touched_) {
            auto it = map_.find(number);
            setMember(screenshots_, number,
                      it != map_.end() && it->second.kind == PictureKind::File && it->second.source == kScreenshotPicture);
        }
        merged_.clear();
        std::set_union(changing_.begin(), changing_.end(), touched_.begin(), touched_.end(), std::back_inserter(merged_));
        changing_.swap(merged_);
        touched_.clear();
    }
    size_t kept = 0;
    for (int number : changing_) {
        auto it = map_.find(number);
        if (it == map_.end()) continue;
        Picture &p = it->second;
        bool changing = stepPicture(p, frame);
        // A picture faded out by an erase with a duration goes once it is invisible.
        if (p.erasing && p.opacity.value() <= 0) {
            setMember(screenshots_, number, false);
            map_.erase(it);
            membership_++;
        } else if (changing) {
            changing_[kept++] = number;
        }
    }
    changing_.resize(kept);
}

void Game::updatePictures() { pictures_.step(frame_); }

void Game::syncPartyGraphics() {
    auto name = [&](size_t i) { return i < systemStrings_.size() ? systemStrings_[i] : std::string(); };
    hero_.chara.graphic = name(10);
    for (size_t i = 0; i < party_.size(); i++) {
        party_[i].chara.graphic = name(11 + i);
        party_[i].chara.visible = !party_[i].chara.graphic.empty();
    }
}

// Keeps the hero in the middle of the screen, without showing past the map's edges.
void Game::updateCamera(bool force) {
    if (!map_ || (scrollLocked_ && !force)) return;
    double tile = gameDat_.tileSize();
    double mapW = map_->width * tile, mapH = map_->height * tile;
    double x = (hero_.chara.x + 0.5) * tile - screenWidth() / 2.0 + scrollX_;
    double y = (hero_.chara.y + 0.5) * tile - screenHeight() / 2.0 + scrollY_;
    cameraX_ = mapW <= screenWidth() ? (mapW - screenWidth()) / 2 : std::clamp(x, 0.0, mapW - screenWidth());
    cameraY_ = mapH <= screenHeight() ? (mapH - screenHeight()) / 2 : std::clamp(y, 0.0, mapH - screenHeight());
}

std::string Game::debugThreads() const {
    std::string out;
    auto add = [&](const char *kind, const Thread &t) {
        if (t.done()) return;
        out += kind;
        for (auto &call : t.stack)
            out += format(" %s%d@%zu", call.commonEvent >= 0 ? "ce" : "ev", call.commonEvent >= 0 ? call.commonEvent : call.mapEvent,
                          call.pc);
        out += format(" wait %d message %d choice %d text %d route %d\n", t.wait, t.waitingMessage, t.waitingChoice, t.waitingText,
                      t.waitingRoute != nullptr);
    };
    for (auto &t : threads_) add("run", t);
    for (auto &t : parallel_) add("parallel", t);
    return out;
}

bool Game::debugTeleport(int mapId, int x, int y) {
    hero_.placeAt(x, y);
    if (!loadMap(mapId)) return false;
    updateCamera(true);
    return true;
}

}  // namespace wolf
