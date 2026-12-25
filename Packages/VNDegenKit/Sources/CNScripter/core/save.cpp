// Save files, in the PC engine's formats, so saves move between VNDegen and Windows both ways. NScripter 2.95 to 3.04
// all write the same layout ("format 2"). docs/nscripter-cleanroom.md says how it was worked out; field names below
// follow what each field was seen to hold. Integers are little-endian int32; strings are Shift-JIS, NUL-terminated.
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <climits>
#include <cstring>
#include <ctime>
#include <exception>
#include <optional>
#include <set>

#include "casepath.h"
#include "engine.h"

namespace vnns {

namespace {

struct Writer {
    Bytes &out;
    void i(int v) {
        uint32_t u = uint32_t(v);
        for (int k = 0; k < 4; k++) out.push_back(uint8_t(u >> (8 * k)));
    }
    void s(const std::string &v) {
        out.insert(out.end(), v.begin(), v.end());
        out.push_back(0);
    }
};

// Positions on the PC Ponscripter engine's doubled screen: doubled as its 32-bit arithmetic does, and halved rounding
// down.
static int doubled(int v) { return int(uint32_t(v) * 2u); }
static int halved(int v) { return int((int64_t(v) - (v < 0 ? 1 : 0)) / 2); }
static int clampInt(int64_t v) { return int(std::clamp<int64_t>(v, INT32_MIN, INT32_MAX)); }
// The PC Ponscripter engine's text area along one side, doubled: cells of the font size and twice the pitch. In
// floating point, since a script's sizes can make the product overflow any integer.
static int textAreaSize(int cells, int size, int pitch) {
    double v = double(cells) * 2 * (double(size) + 2 * double(pitch));
    return int(std::clamp(v, double(INT32_MIN), double(INT32_MAX)));
}

struct Reader {
    const Bytes &d;
    size_t p = 0;
    bool bad = false;
    int i() {
        if (p + 4 > d.size()) {
            bad = true;
            return 0;
        }
        int v = int32_t(le32(&d[p]));
        p += 4;
        return v;
    }
    std::string s() {
        size_t e = p;
        while (e < d.size() && d[e]) e++;
        if (e >= d.size()) {
            bad = true;
            p = d.size();  // every later read fails at once
            return {};
        }
        std::string v(reinterpret_cast<const char *>(&d[p]), e - p);
        p = e + 1;
        return v;
    }
    // A count of strings that follow, each at least one byte, so it can't be more than the bytes left.
    size_t count() {
        int n = i();
        if (n < 0 || size_t(n) > d.size() - std::min(p, d.size())) {
            bad = true;
            return 0;
        }
        return size_t(n);
    }
};

uint32_t rgbOf(uint32_t px) { return uint32_t(chR(px)) << 16 | uint32_t(chG(px)) << 8 | uint32_t(chB(px)); }
uint32_t pxOf(uint32_t rgb) { return rgba(int(rgb >> 16 & 255), int(rgb >> 8 & 255), int(rgb & 255)); }

std::string joinPath(const std::string &a, const std::string &b) { return a.empty() ? b : a + "\\" + b; }

}  // namespace

// ---- the savepoint ----

bool Engine::insideTextGosub() const {
    return std::any_of(stack_.begin(), stack_.end(), [](const Frame &f) { return f.kind == Frame::TextGosub; });
}

// Freezes the savepoint at the statement starting now: the state without the message history, which saves take as
// it is when they're written.
void Engine::freezeSavepoint(bool atTextHead) {
    (void)atTextHead;
    savepoint_.clear();
    serializeState(savepoint_);
    savepointCalls_ = callFlags();
    savepointLine_ = stmtStart_.line;
    savepointStmt_ = stmtStart_.stmt;
    savepointLive_ = false;
}

// Called as each statement starts. Until the first text, saves record the statement that saves. A text line that
// opens a page freezes the savepoint at its head, and it stays there through any commands until the next page, saveon
// or saveoff.
void Engine::noteStatementStart(bool text) {
    stmtStart_ = cur_;
    if (defineMode_ || !text) return;
    // Every Ponscripter page's head is kept, so a textgosub installed mid-page still saves from it.
    if (ponscripter_ && !pageHeadTaken_) {
        pageHead_.clear();
        serializeState(pageHead_);
        pageHeadCalls_ = callFlags();
        pageHeadLine_ = cur_.line;
        pageHeadStmt_ = cur_.stmt;
        pageHeadTaken_ = true;
    }
    if (ponsSaves()) {
        // Before the first text, saves follow the statement that saves, as in NScripter.
        if (savepointLive_ || (saveOn_ && !preTextGosub_.empty())) {
            savepoint_ = pageHead_;
            savepointCalls_ = pageHeadCalls_;
            savepointLine_ = pageHeadLine_;
            savepointStmt_ = pageHeadStmt_;
            savepointLive_ = false;
        }
        return;
    }
    bool newPage = page_.empty() && pageText_.empty();
    if (newPage || savepointLive_) freezeSavepoint(true);
}

// ---- serializing ----

// Everything a save holds up to the message history.
// A Ponscripter game saves in the PC Ponscripter engine's format (black box: lab saves): NScripter's, after a "PNS"
// header, with positions on the doubled screen, the window by its size in doubled pixels, sprites' shown flags with
// bit 1 set, its own call stack records, no ruby settings, and ten more fields where NScripter keeps its tail and
// message history.
void Engine::serializeState(Bytes &out) {
    Writer w{out};
    const SaveExtras &x = extras_;
    const bool pns = ponscripter_;
    auto pos = [&](int v) { return pns ? doubled(v) : v; };
    if (pns) {
        out.insert(out.end(), {'P', 'N', 'S', 2, 6});
        for (int v : x.pnsHead) w.i(v);
    } else {
        w.i(2);
    }
    w.i(win_.bold ? 1 : 0);
    w.i(win_.shadow ? 1 : 0);
    w.i(x.h12);
    w.i(rmode_ ? 1 : 0);
    // The text color is stored red, blue, green. The PC Ponscripter engine stores white there, whatever textcolor set.
    uint32_t color = pns ? x.pnsColor : textColor_;
    w.i(chR(color));
    w.i(chB(color));
    w.i(chG(color));
    w.s(x.h32);
    w.s(x.h33);
    w.i(windowEffect_.type);
    w.i(windowEffect_.duration);
    w.s(windowEffect_.mask);
    if (pns) {
        // The text area's size: columns of the font width and twice the pitch, rows of the height and twice the
        // spacing, all doubled. The font width isn't kept; Ponscripter's is its height.
        w.i(doubled(win_.tx));
        w.i(doubled(win_.ty));
        w.i(textAreaSize(win_.cols, win_.fw, win_.px));
        w.i(textAreaSize(win_.rows, win_.fh, win_.py));
        w.i(doubled(win_.fh));
        w.i(x.pnsWindow);
        w.i(doubled(win_.px));
        w.i(doubled(win_.py));
    } else {
        w.i(win_.tx);
        w.i(win_.ty);
        w.i(win_.cols);
        w.i(win_.rows);
        w.i(win_.fw);
        w.i(win_.fh);
        w.i(win_.fw + win_.px);
        w.i(win_.fh + win_.py);
    }
    w.i(win_.imageWindow ? -1 : int(rgbOf(win_.color)));
    w.i(textSpeed_);
    w.i(pos(win_.x1));
    w.i(pos(win_.y1));
    w.i(pos(win_.x2));
    w.i(pos(win_.y2));
    w.s(win_.imageWindow ? win_.imageTag : std::string());
    for (int v : x.h100) w.i(v);
    w.s(scene_.bgTag);
    for (const Sprite &s : scene_.ld) w.s(s.loaded ? s.img.tag : std::string());
    for (const Sprite &s : scene_.ld) w.i(pos(s.x));
    for (const Sprite &s : scene_.ld) w.i(pos(s.y));
    for (int q : x.ldQ) w.i(q);
    for (const Sprite &s : scene_.ld) w.i(s.alpha);
    for (const Sprite &s : scene_.sp) {
        w.s(s.img.tag);
        w.i(pos(s.x));
        w.i(pos(s.y));
        w.i((s.visible ? 1 : 0) | (pns ? 2 : 0));
        w.i(s.cell);
        w.i(s.alpha);
    }
    for (int k = 0; k < globalBorder_ && size_t(k) < num_.size(); k++) {
        w.i(num_[size_t(k)]);
        w.s(str_[size_t(k)]);
    }
    // The call stack, flattened: a gosub is its return offset; a for loop is variable, limit, step and the negated
    // offset of its body. textgosub frames aren't saved: the savepoint is the head of their text page. Ponscripter
    // writes minus the number of frames, then each frame outermost first: 0 and the return offset for a gosub, 1, the
    // body's offset, variable, limit and step for a for loop.
    std::vector<int> stack;
    int frames = 0;
    for (const Frame &f : stack_) {
        if (f.kind == Frame::TextGosub) continue;
        frames++;
        if (pns && f.kind == Frame::For) {
            stack.insert(stack.end(), {1, int(f.pos), f.var, f.to, f.step});
        } else if (pns) {
            stack.insert(stack.end(), {0, int(f.pos)});
        } else if (f.kind == Frame::For) {
            stack.insert(stack.end(), {f.var, f.to, f.step, -int(f.pos)});
        } else {
            stack.push_back(int(f.pos));
        }
    }
    w.i(pns ? -frames : int(stack.size()));
    for (int v : stack) w.i(v);
    w.i(scene_.monocro ? 1 : 0);
    uint32_t mono = scene_.monocroColor;
    w.i(chB(mono));
    w.i(chG(mono));
    w.i(chR(mono));
    w.i(scene_.nega);
    w.s(x.pStr1);
    w.s(waveName_);
    w.i(x.waveA);
    w.i(x.waveB);
    w.i(waveLoop_ ? 1 : 0);
    w.i(x.waveC);
    bool bgmLooping = !bgmName_.empty() && bgmLoop_;
    w.i(bgmLooping ? 1 : 0);
    w.i(bgmLooping || !loopBgmTail_.empty() ? 1 : 0);
    w.s(bgmLooping ? bgmName_ : std::string());
    w.i(eraseOnEffect_ ? 1 : 0);
    w.i(x.pInt4);
    for (const Scene::Bar &b : scene_.bars) {
        w.i(b.value);
        w.i(b.on ? b.x : -1);
        w.i(b.y);
        w.i(b.w);
        w.i(b.h);
        w.i(b.max);
        w.i(int(rgbOf(b.color)));
    }
    for (const Scene::Prnum &p : scene_.prnums) {
        w.i(p.value);
        w.i(p.on ? p.x : -1);
        w.i(p.y);
        w.i(p.w);
        w.i(p.h);
        w.i(int(rgbOf(p.color)));
    }
    w.i(x.qInt1);
    w.i(pns ? x.pnsAllSp : scene_.allSpHidden ? 1 : 0);  // allsphide leaves the PC Ponscripter engine's alone
    w.i(x.qInt2);
    w.s(btnImage_.tag);
    for (int idx : arrayOrder_)
        for (int v : arrays_[idx].data) w.i(v);
    w.i(x.qInt3);
    w.i(x.qInt4);
    w.s(loopBgmHead_);
    w.s(loopBgmTail_);
    if (!pns) {
        w.i(rubyOn_ ? 1 : 0);
        w.i(rubyOn_ ? rubyW_ : 0);
        w.i(rubyOn_ ? rubyH_ : 0);
        w.s(rubyFont_);
    }
    w.i(x.qInt5);
    for (const Sprite2 &q : scene_.sp2) {
        w.s(q.img.tag);
        w.i(pos(q.cx));
        w.i(pos(q.cy));
        w.i(q.scaleX);
        w.i(q.scaleY);
        w.i(q.rot);
        w.i((q.visible ? 1 : 0) | (pns ? 2 : 0));
        w.i(q.alpha);
        w.i(q.blend == Blend::Add ? 1 : q.blend == Blend::Sub ? 2 : 0);
    }
    if (pns) {
        for (int v : x.pnsTail) w.i(v);
        return;
    }
    for (int k = 0; k < 8; k++) {
        int v = x.tail[k];
        if (k == 2) v = windowShown_ ? 1 : 0;  // whether the text window is up
        if (k == 4) v = scene_.allSpHidden ? 1 : 0;
        if (k == 5) v = scene_.allSp2Hidden ? 1 : 0;
        w.i(v);
    }
    w.s(x.tStr);
    w.i(width_ / 4);
    w.i(width_ / 2);
    w.i(width_ * 3 / 4);
    w.i(underline_);
}

// The message history as it is now, then the savepoint's script position.
void Engine::serializeTail(Bytes &out, int line, int stmt) {
    Writer w{out};
    // The PC Ponscripter engine keeps no message history in a save.
    if (ponscripter_) {
        w.i(line);
        w.i(stmt);
        return;
    }
    w.i(int(log_.size()));
    for (const std::string &p : log_) w.s(p);
    w.i(int(logTags_.size()));
    for (const std::string &t : logTags_) w.s(t);
    w.i(line);
    w.i(stmt);
}

// Reads a save into the engine and positions the script at its savepoint.
bool Engine::restoreState(const Bytes &data, std::string *error) {
    Reader r{data};
    SaveExtras x;
    const bool pns = ponscripter_;
    auto pos = [&](int v) { return pns ? halved(v) : v; };
    if (pns) {
        if (data.size() < 5 || memcmp(data.data(), "PNS", 3) != 0) {
            if (error) *error = "not a Ponscripter save";
            return false;
        }
        r.p = 5;
        for (int &v : x.pnsHead) v = r.i();
    } else if (r.i() != 2) {
        if (error) *error = "not an NScripter format-2 save";
        return false;
    }
    Scene sc;
    win_.bold = r.i() != 0;
    win_.shadow = r.i() != 0;
    x.h12 = r.i();
    rmode_ = r.i() != 0;
    int tr = r.i(), tb = r.i(), tg = r.i();
    textColor_ = rgba(tr, tg, tb);
    if (pns) x.pnsColor = textColor_;
    x.h32 = r.s();
    x.h33 = r.s();
    windowEffect_.type = r.i();
    windowEffect_.duration = r.i();
    windowEffect_.mask = r.s();
    if (pns) {
        win_.tx = ponsOrigin(halved(r.i()));
        win_.ty = ponsOrigin(halved(r.i()));
        int width = r.i(), height = r.i();
        win_.fh = win_.fw = halved(r.i());
        x.pnsWindow = r.i();
        win_.px = halved(r.i());
        win_.py = halved(r.i());
        int64_t cell = 2 * (int64_t(win_.fw) + 2 * int64_t(win_.px));
        int64_t line = 2 * (int64_t(win_.fh) + 2 * int64_t(win_.py));
        win_.cols = cell > 0 ? clampInt(width / cell) : 0;
        win_.rows = line > 0 ? clampInt(height / line) : 0;
    } else {
        win_.tx = r.i();
        win_.ty = r.i();
        win_.cols = r.i();
        win_.rows = r.i();
        win_.fw = r.i();
        win_.fh = r.i();
        win_.px = r.i() - win_.fw;
        win_.py = r.i() - win_.fh;
    }
    int color = r.i();
    textSpeed_ = r.i();
    win_.x1 = pos(r.i());
    win_.y1 = pos(r.i());
    win_.x2 = pos(r.i());
    win_.y2 = pos(r.i());
    std::string winImage = r.s();
    win_.imageWindow = color == -1;
    if (win_.imageWindow) {
        win_.imageTag = winImage;
        loadImage(winImage, win_.image);
    } else {
        win_.color = pxOf(uint32_t(color));
    }
    for (int &v : x.h100) v = r.i();
    sc.bgTag = r.s();
    std::string ldTags[3];
    for (auto &t : ldTags) t = r.s();
    int ldx[3], ldy[3], lda[3];
    for (int &v : ldx) v = pos(r.i());
    for (int &v : ldy) v = pos(r.i());
    for (int &v : x.ldQ) v = r.i();
    for (int &v : lda) v = r.i();
    for (int k = 0; k < 3; k++) {
        Sprite &s = sc.ld[size_t(k)];
        if (!ldTags[k].empty() && loadImage(ldTags[k], s.img)) s.loaded = s.visible = true;
        s.img.tag = ldTags[k];
        s.x = ldx[k];
        s.y = ldy[k];
        s.alpha = lda[k];
    }
    for (Sprite &s : sc.sp) {
        std::string tag = r.s();
        s.x = pos(r.i());
        s.y = pos(r.i());
        s.visible = (r.i() & (pns ? 1 : ~0)) != 0;
        s.cell = r.i();
        s.alpha = r.i();
        if (!tag.empty() && loadImage(tag, s.img)) s.loaded = true;
        s.img.tag = tag;
        if (!s.loaded) s.visible = false;
    }
    for (int k = 0; k < globalBorder_ && size_t(k) < num_.size(); k++) {
        num_[size_t(k)] = r.i();
        str_[size_t(k)] = r.s();
    }
    std::vector<Frame> frames;
    if (pns) {
        // Minus the number of frames, then each outermost first: 1 for a for loop, 0 for a gosub.
        int64_t n = -int64_t(r.i());
        bool malformed = n < 0;
        for (int64_t k = 0; k < n && !r.bad && !malformed; k++) {
            Frame f;
            int kind = r.i(), at = r.i();
            malformed = (kind != 0 && kind != 1) || at < 0 || size_t(at) > script_.text().size();
            f.pos = size_t(std::max(at, 0));
            if (kind == 1) {
                f.kind = Frame::For;
                f.var = r.i();
                f.to = r.i();
                f.step = r.i();
            }
            frames.push_back(f);
        }
        if (malformed || r.bad) {
            if (error) *error = "the save's call stack is malformed";
            return false;
        }
    } else {
        int n = r.i();
        std::vector<int> flat;
        for (int k = 0; k < n && !r.bad; k++) flat.push_back(r.i());
        // Read the stack from the top down: a negative entry ends a for loop's four.
        for (int k = int(flat.size()); k > 0;) {
            Frame f;
            int v = flat[size_t(k - 1)];
            if (v < 0 && k >= 4) {
                f.kind = Frame::For;
                f.var = flat[size_t(k - 4)];
                f.to = flat[size_t(k - 3)];
                f.step = flat[size_t(k - 2)];
                f.pos = size_t(-v);
                k -= 4;
            } else {
                f.kind = Frame::Gosub;
                f.pos = size_t(std::max(v, 0));
                k -= 1;
            }
            frames.push_back(f);
        }
        std::reverse(frames.begin(), frames.end());
    }
    sc.monocro = r.i() != 0;
    int mb = r.i(), mg = r.i(), mr = r.i();
    sc.monocroColor = rgba(mr, mg, mb);
    sc.nega = r.i();
    x.pStr1 = r.s();
    std::string wave = r.s();
    x.waveA = r.i();
    x.waveB = r.i();
    bool waveLoop = r.i() != 0;
    x.waveC = r.i();
    bool bgmOn = r.i() != 0;
    r.i();  // also set for loopbgm
    std::string bgm = r.s();
    eraseOnEffect_ = r.i() != 0;
    x.pInt4 = r.i();
    for (Scene::Bar &b : sc.bars) {
        b.value = r.i();
        b.x = r.i();
        b.on = b.x != -1;
        b.y = r.i();
        b.w = r.i();
        b.h = r.i();
        b.max = r.i();
        b.color = pxOf(uint32_t(r.i()));
    }
    for (Scene::Prnum &p : sc.prnums) {
        p.value = r.i();
        p.x = r.i();
        p.on = p.x != -1;
        p.y = r.i();
        p.w = r.i();
        p.h = r.i();
        p.color = pxOf(uint32_t(r.i()));
    }
    x.qInt1 = r.i();
    if (pns) x.pnsAllSp = r.i();
    else sc.allSpHidden = r.i() != 0;
    x.qInt2 = r.i();
    std::string btndef = r.s();
    for (int idx : arrayOrder_)
        for (int &v : arrays_[idx].data) v = r.i();
    x.qInt3 = r.i();
    x.qInt4 = r.i();
    std::string loopHead = r.s(), loopTail = r.s();
    if (!pns) {
        rubyOn_ = r.i() != 0;
        int rw = r.i(), rh = r.i();
        if (rubyOn_) {
            rubyW_ = rw;
            rubyH_ = rh;
        }
        rubyFont_ = r.s();
    }
    x.qInt5 = r.i();
    // A fresh game saves an unused slot's alpha as -1, but the PC engine's load leaves it 255, which the next save
    // writes (black box: a save made after loading). The loaded file stands in for the state until the game moves
    // on, so it gets the same change; unusedAlpha holds where.
    std::vector<size_t> unusedAlpha;
    for (Sprite2 &q : sc.sp2) {
        std::string tag = r.s();
        q.cx = pos(r.i());
        q.cy = pos(r.i());
        q.scaleX = r.i();
        q.scaleY = r.i();
        q.rot = r.i();
        q.visible = (r.i() & (pns ? 1 : ~0)) != 0;
        if (tag.empty()) unusedAlpha.push_back(r.p);
        q.alpha = r.i();
        int blend = r.i();
        q.blend = blend == 1 ? Blend::Add : blend == 2 ? Blend::Sub : Blend::Normal;
        if (!tag.empty() && loadImage(tag, q.img)) q.loaded = true;
        q.img.tag = tag;
        if (tag.empty()) q.alpha = 255;
    }
    std::vector<std::string> log, tags;
    size_t historyAt;
    if (pns) {
        // The PC Ponscripter engine keeps neither the text state nor a message history; the language shown stays.
        for (int &v : x.pnsTail) v = r.i();
        historyAt = r.p;
    } else {
        for (int &v : x.tail) v = r.i();
        sc.allSp2Hidden = x.tail[5] != 0;
        x.tStr = r.s();
        r.i();
        r.i();
        r.i();  // standing image centres follow from the screen width
        underline_ = r.i();
        historyAt = r.p;
        log.resize(r.count());
        for (auto &p : log) p = r.s();
        tags.resize(r.count());
        for (auto &t : tags) t = r.s();
    }
    int line = r.i(), stmt = r.i();
    bool windowUp = x.tail[2] != 0;
    if (r.bad) {
        if (error) *error = "the save is shorter than its contents need";
        return false;
    }
    // Each frame's line, statement and, for a user command, how far getparam read. innerLine is where the call was
    // when saved.
    auto finishFrame = [&](Frame &f, int innerLine) {
        f.pos = std::min(f.pos, script_.text().size());
        f.line = script_.lineAt(f.pos);
        // The statement index of a return position: the ':' separators before it on its line, outside strings.
        f.stmt = 0;
        const std::string &t = script_.text();
        size_t stmtStart = script_.lineStart(f.line);
        char quote = 0;
        for (size_t p = stmtStart; p < f.pos; p += charLen(t, p)) {
            if (quote) {
                if (t[p] == quote) quote = 0;
                continue;
            }
            if (t[p] == '"' || t[p] == '`') quote = t[p];
            if (!quote && t[p] == ':') {
                f.stmt++;
                stmtStart = p + 1;
            }
        }
        // A return into a statement whose command, after any if's condition, is a user command is a defsub call,
        // which getparam may still read. The interpreter's own parser finds that command, dispatching names as it
        // does: _name is the built-in, then a user command, then if and notif. Reading a condition only reads
        // variables; its errors aren't the player's, so they aren't logged.
        if (f.kind == Frame::Gosub) {
            // Restored on every exit, including the exception a corrupt save's nesting guard throws.
            quietErrors_++;
            struct Restore {
                Engine &e;
                Cursor cur;
                ~Restore() {
                    e.cur_ = cur;
                    e.quietErrors_--;
                }
            } restore{*this, cur_};
            cur_ = Cursor{stmtStart, f.line, f.stmt};
            // The call's arguments start after the spaces that follow its name; getparam moved past some.
            auto userCommand = [&]() {
                f.hasParams = cur_.pos <= f.pos;
                skipSpaces();
                f.paramsRead = f.hasParams && f.pos > cur_.pos;
            };
            size_t call = std::string::npos;  // where the user command's name ends
            for (;;) {
                std::string word = readWord();
                bool builtin = word.size() > 1 && word[0] == '_' && commandTable().count(word.substr(1));
                std::string name = builtin ? word.substr(1) : word;
                if (!builtin && defsubs_.count(name)) {
                    call = cur_.pos;
                    break;
                }
                if (name != "if" && name != "notif") break;
                readCondition();
            }
            // In Ponscripter a word after a command's arguments starts the next command, without a colon, so the user
            // command may stand later, and a user command's name may also be an argument (an alias). Its names before
            // the return position, after a space and outside strings, are the candidates: the call is the one whose
            // label holds where the call was when saved (the next frame's return position, or the save's own for the
            // innermost), else the statement's head as NScripter reads it, else the last.
            if (ponscripter_) {
                // A built-in that pushes a plain frame, standing as a command: its first argument (a label or a
                // string) follows, not a comma, as it would where the word is an alias another command reads.
                auto plainCall = [&](const std::string &word, size_t end) {
                    std::string name = word.size() > 1 && word[0] == '_' ? word.substr(1) : word;
                    size_t q = end;
                    while (q < t.size() && (t[q] == ' ' || t[q] == '\t')) q++;
                    char next = q < t.size() ? t[q] : '\n';
                    if (name == "gosub" || name == "selgosub" || name == "csel") {
                        if (next == '*' || next == '$' || next == '"' || next == '`') return true;
                        size_t w = q;  // or a string alias standing for the label or string
                        while (w < t.size() && (isalnum(uint8_t(t[w])) || t[w] == '_')) w++;
                        return w > q && strAlias_.count(lowerAscii(t.substr(q, w - q)));
                    }
                    return luaCommands_.count(word) && next != ',';
                };
                std::string callee(script_.labelAt(innerLine));
                size_t last = std::string::npos, named = std::string::npos, lastGosub = std::string::npos;
                char quote = 0;
                for (size_t p = stmtStart; p < f.pos;) {
                    char c = t[p];
                    if (quote || c == '"' || c == '`') {
                        quote = quote ? (c == quote ? 0 : quote) : c;
                        p += charLen(t, p);
                        continue;
                    }
                    if (!(isalpha(uint8_t(c)) || c == '_')) {
                        p += charLen(t, p);
                        continue;
                    }
                    char before = p > stmtStart ? t[p - 1] : ' ';
                    cur_.pos = p;
                    std::string word = readWord();
                    size_t end = std::max(cur_.pos, p + 1);
                    if ((before == ' ' || before == '\t') && end <= f.pos && defsubs_.count(word)) {
                        last = end;
                        if (word == callee && named == std::string::npos) named = end;
                    }
                    if (end <= f.pos && (before == ' ' || before == '\t') && plainCall(word, end)) lastGosub = end;
                    p = end;
                }
                if (named != std::string::npos) call = named;
                else if (call == std::string::npos) call = last;
                // A command that pushes a plain frame (gosub, selgosub, csel, a Lua command) after the user command's
                // name made the call: the frame is that command's, with no arguments.
                if (lastGosub != std::string::npos && (call == std::string::npos || lastGosub > call))
                    call = std::string::npos;
            }
            if (call != std::string::npos) {
                cur_.pos = call;
                userCommand();
            }
        }
    };
    for (size_t k = 0; k < frames.size(); k++) {
        int inner = k + 1 < frames.size() ? script_.lineAt(std::min(frames[k + 1].pos, script_.text().size()))
                                          : std::clamp(line, 0, script_.lineCount() - 1);
        finishFrame(frames[k], inner);
        // A save VNDegen wrote keeps beside it which calls are user commands', so it needn't be worked out.
        if (pns && loadedCalls_.size() == frames.size() && frames[k].kind == Frame::Gosub) {
            frames[k].hasParams = loadedCalls_[k] & 1;
            frames[k].paramsRead = loadedCalls_[k] & 2;
        }
    }

    // Commit: the scene, sound, text and the script position. A movie playing now belongs to the game left behind.
    stopMovie();
    if (sc.bgTag == "black" || sc.bgTag == "white" || (!sc.bgTag.empty() && sc.bgTag[0] == '#')) {
        sc.bgColor = sc.bgTag == "white" ? rgba(255, 255, 255) : sc.bgTag == "black" ? rgba(0, 0, 0) : pxOf(uint32_t(strtoul(sc.bgTag.c_str() + 1, nullptr, 16)));
    } else if (!sc.bgTag.empty()) {
        loadBackground(sc.bgTag, sc.bg);
    }
    extras_ = x;
    scene_ = std::move(sc);
    commitScene();
    btnImage_ = LoadedImage();
    if (!btndef.empty()) loadImage(btndef, btnImage_);
    log_ = std::move(log);
    logTags_ = std::move(tags);
    textLang_ = -1;
    ponsStyle_ = PonsStyle();
    caretText_ = false;
    page_.clear();
    pageText_.clear();
    pageHeadTaken_ = false;
    resetPen();
    windowShown_ = windowUp;
    stack_ = std::move(frames);
    buttons_.clear();
    pendingChars_.clear();
    inTextLine_ = false;
    wait_ = WaitKind::None;
    onWaitDone_ = nullptr;
    effect_.active = false;
    for (int c = 0; c < 50; c++) audio_.stop(c);
    audio_.stop(AudioMixer::kWave);
    waveName_.clear();
    waveLoop_ = false;
    if (waveLoop && !wave.empty()) {
        Bytes d;
        if (readSound(wave, d)) audio_.play(AudioMixer::kWave, std::move(d), true, volSe_);
        waveName_ = wave;
        waveLoop_ = true;
    }
    loopBgmPending_ = false;
    loopBgmHead_ = loopHead;
    loopBgmTail_ = loopTail;
    if (bgmOn && !bgm.empty()) {
        if (bgm != bgmName_ || !bgmLoop_ || !audio_.playing(AudioMixer::kBgm)) playBgm(bgm, true);
    } else if (!loopTail.empty()) {
        Bytes d;
        if (readSound(loopTail, d)) audio_.play(AudioMixer::kBgm, std::move(d), true, volBgm_);
        bgmName_.clear();
        bgmLoop_ = false;
    } else {
        audio_.stop(AudioMixer::kBgm);
        bgmName_.clear();
        bgmLoop_ = false;
    }
    jumpToLine(std::clamp(line, 0, script_.lineCount() - 1));
    // A statement number past the line's last statement stops at the line's end.
    for (int k = 0; k < stmt; k++) {
        skipStatement();
        if (peek() != ':') break;
        cur_.pos++;
        cur_.stmt++;
    }
    // The loaded save is the savepoint until the game moves on.
    savepoint_.assign(data.begin(), data.begin() + long(historyAt));
    for (size_t at : unusedAlpha)
        if (at + 4 <= savepoint_.size()) {
            savepoint_[at] = 255;
            savepoint_[at + 1] = savepoint_[at + 2] = savepoint_[at + 3] = 0;
        }
    savepointCalls_ = callFlags();
    savepointLine_ = line;
    savepointStmt_ = stmt;
    savepointLive_ = false;
    return true;
}

// ---- save slots ----

std::vector<uint8_t> Engine::callFlags() const {
    std::vector<uint8_t> flags;
    for (const Frame &f : stack_)
        if (f.kind != Frame::TextGosub) flags.push_back(uint8_t((f.hasParams ? 1 : 0) | (f.paramsRead ? 2 : 0)));
    return flags;
}

// The record of a save's calls beside it, saveN.dat.calls: "VNDCALLS", the save's FNV-1a hash, then a byte per frame.
// Another save in the slot, one synced or copied in from a PC, doesn't match the hash, and its calls are worked out.
static uint64_t fnv1a(const Bytes &data) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t b : data) h = (h ^ b) * 1099511628211ull;
    return h;
}

// The hash a call record file names, if it is one.
static std::optional<uint64_t> recordHash(const std::string &path) {
    Bytes record;
    if (!readFile(path, record) || record.size() < 16 || memcmp(record.data(), "VNDCALLS", 8) != 0) return {};
    uint64_t h = 0;
    for (int k = 0; k < 8; k++) h |= uint64_t(record[8 + size_t(k)]) << (8 * k);
    return h;
}

std::string Engine::saveFilePath(const std::string &file) const { return fs_.hostPath(joinPath(saveDir_, file)); }

std::string Engine::savePath(int slot) const {
    return fs_.hostPath(joinPath(saveDir_, "save" + std::to_string(slot) + ".dat"));
}

bool Engine::saveGame(int slot, const std::string &note) {
    luaCallback("save", slot);
    Bytes data;
    if (savepointLive_) {
        serializeState(data);
        serializeTail(data, stmtStart_.line, stmtStart_.stmt);
    } else {
        data = savepoint_;
        serializeTail(data, savepointLine_, savepointStmt_);
    }
    if (!note.empty() || savegame2_ || ponscripter_) {
        // savegame2's note follows the position: the note in double quotes, then '*'. Ponscripter always writes one.
        data.push_back('"');
        data.insert(data.end(), note.begin(), note.end());
        data.push_back('"');
        data.push_back('*');
    }
    std::string path = savePath(slot);
    // A Ponscripter save's call record is written first, beside the old one: if it can't be, the save fails. It takes
    // the old one's place only once the save is written, so a save that fails leaves the slot's save and record as
    // they were.
    std::string record = path + ".calls", pending = record + ".new";
    if (ponscripter_) {
        // A record a failed move left as .new may be the only one matching the save now in the slot: it goes into
        // place before this save's takes its name, or this save fails.
        Bytes current;
        struct stat st;
        if (lstat(path.c_str(), &st) == 0 && !readFile(path, current)) {
            logf("could not read %s to keep its call record, so the save isn't written", path.c_str());
            return false;
        }
        if (!current.empty()) {
            uint64_t h = fnv1a(current);
            if (recordHash(pending) == std::optional<uint64_t>(h) && recordHash(record) != std::optional<uint64_t>(h) &&
                rename(pending.c_str(), record.c_str()) != 0) {
                logf("could not move %s into place, so the save isn't written", pending.c_str());
                return false;
            }
        }
        std::vector<uint8_t> flags = savepointLive_ ? callFlags() : savepointCalls_;
        Bytes bytes = {'V', 'N', 'D', 'C', 'A', 'L', 'L', 'S'};
        uint64_t h = fnv1a(data);
        for (int k = 0; k < 8; k++) bytes.push_back(uint8_t(h >> (8 * k)));
        bytes.insert(bytes.end(), flags.begin(), flags.end());
        if (!fs_.write(pending, bytes.data(), bytes.size())) {
            logf("could not write %s", pending.c_str());
            return false;
        }
    }
    if (!fs_.write(path, data.data(), data.size())) {
        logf("could not write %s", path.c_str());
        if (ponscripter_) remove(pending.c_str());
        return false;
    }
    // If the record can't take its place, it stays as .new, where a load finds it too.
    if (ponscripter_ && rename(pending.c_str(), record.c_str()) != 0)
        logf("could not move %s into place", pending.c_str());
    saveSystemData();
    return true;
}

bool Engine::loadGame(int slot) {
    Bytes data;
    if (!readFile(savePath(slot), data)) return false;
    // A note from savegame2 isn't part of the state.
    // restoreState finds a broken save only after reading part of it into these, and the file log through the images
    // it loads; the rest waits until the save has read through. Image caches only hold what's on disk. The PC engine goes on as if nothing happened, so they're put back if the load fails.
    auto win = win_;
    auto windowEffect = windowEffect_;
    auto num = num_;
    auto str = str_;
    auto arrays = arrays_;
    auto rubyFont = rubyFont_;
    uint32_t textColor = textColor_;
    int textSpeed = textSpeed_, rubyW = rubyW_, rubyH = rubyH_, underline = underline_;
    bool rmode = rmode_, eraseOnEffect = eraseOnEffect_, rubyOn = rubyOn_;
    auto fileLog = fileLog_;  // images loaded on the way count as seen
    auto fileLogOrder = fileLogOrder_;
    loadedCalls_.clear();
    // The save's call record: the one in place, or one a save left beside it.
    for (const char *suffix : {".calls", ".calls.new"}) {
        Bytes record;
        if (!ponscripter_ || !loadedCalls_.empty() || !readFile(savePath(slot) + suffix, record) ||
            record.size() < 16 || memcmp(record.data(), "VNDCALLS", 8) != 0)
            continue;
        uint64_t h = 0;
        for (int k = 0; k < 8; k++) h |= uint64_t(record[8 + size_t(k)]) << (8 * k);
        if (h == fnv1a(data)) loadedCalls_.assign(record.begin() + 16, record.end());
    }
    std::string error;
    bool restored = false;
    try {
        restored = restoreState(data, &error);
    } catch (const std::exception &ex) {  // a forged save's nesting, met while finding a call's command
        error = ex.what();
    }
    loadedCalls_.clear();
    if (!restored) {
        logf("save %d: %s", slot, error.c_str());
        win_ = std::move(win);
        windowEffect_ = std::move(windowEffect);
        num_ = std::move(num);
        str_ = std::move(str);
        arrays_ = std::move(arrays);
        rubyFont_ = std::move(rubyFont);
        textColor_ = textColor;
        textSpeed_ = textSpeed;
        rubyW_ = rubyW;
        rubyH_ = rubyH;
        underline_ = underline;
        rmode_ = rmode;
        eraseOnEffect_ = eraseOnEffect;
        rubyOn_ = rubyOn;
        fileLog_ = std::move(fileLog);
        fileLogOrder_ = std::move(fileLogOrder);
        return false;
    }
    clearBlt();  // blt's drawing isn't part of a save
    luaCallback("load", slot);
    if (!loadGosub_.empty()) gosub(cur_.pos, cur_.line, cur_.stmt, loadGosub_);
    return true;
}

bool Engine::loadSlot(int slot) {
    // The define block sets what saves don't hold (aliases, effects, arrays); run it to `game` first.
    for (int guard = 0; defineMode_ && !ended_ && guard < 1000000; guard++) executeStatement();
    return loadGame(slot);
}

bool Engine::readSaveInfo(int slot, SaveInfo &info) {
    struct stat st;
    std::string path = savePath(slot);
    if (stat(path.c_str(), &st) != 0) return false;
    struct tm lt;
    time_t t = st.st_mtime;
    localtime_r(&t, &lt);
    info.month = lt.tm_mon + 1;
    info.day = lt.tm_mday;
    info.hour = lt.tm_hour;
    info.minute = lt.tm_min;
    // savegame2's note: the bytes between the last two quotes, before the trailing '*'.
    Bytes data;
    if (readFile(path, data) && data.size() >= 3 && data.back() == '*' && data[data.size() - 2] == '"') {
        size_t end = data.size() - 2;
        size_t start = end;
        while (start > 0 && data[start - 1] != '"') start--;
        if (start > 0) info.note.assign(reinterpret_cast<const char *>(&data[start]), end - start);
    }
    return true;
}

// ---- system data: global variables, the file and label logs, read text ----

// A Ponscripter game copied from a PC brings its saves in the PC engine's saves folder, which VNDegen reads but never
// writes. The first time the game runs with no save slot of VNDegen's own, they're copied into VNDegen's folder:
// saveN.dat, global.sav, envdata and screenshot\*.bmp, the set the save sync restores, each only where VNDegen has no
// file of that name. VNDegen's folder is opened without following a link and held open, and every file goes in under
// a name of its own first, then takes its real name only if that's still free, so nothing outside the folder is
// written and nothing there replaced. A list of the files, written before any goes in, makes them VNDegen's own: a run
// cut short is finished by the next, and the list becomes the note that keeps it to once.
void Engine::importPcSaves() {
    static const char *kNote = "vndegen-imported-pc-saves.txt", *kPending = "vndegen-importing-pc-saves.txt";
    struct Entry {
        std::string name;
        bool folder;
    };
    // A folder's entries, by name, without following links; failed is set when it can't be listed.
    auto listAt = [](int dirFd, bool &failed) {
        std::vector<Entry> out;
        int fd = dup(dirFd);
        DIR *d = fd >= 0 ? fdopendir(fd) : nullptr;
        if (!d) {
            if (fd >= 0) close(fd);
            failed = true;
            return out;
        }
        while (dirent *e = readdir(d)) {
            std::string name = e->d_name;
            struct stat st;
            if (name == "." || name == "..") continue;
            bool folder = fstatat(dirFd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode);
            out.push_back({name, folder});
        }
        closedir(d);
        return out;
    };
    auto findFolder = [](const std::vector<Entry> &entries, const char *name) {
        for (const Entry &e : entries)
            if (lowerAscii(e.name) == name) return e.name;
        return std::string();
    };
    auto slot = [](const std::string &name) {
        std::string low = lowerAscii(name);
        if (low.size() <= 8 || low.compare(0, 4, "save") != 0 || low.compare(low.size() - 4, 4, ".dat") != 0)
            return false;
        return std::all_of(low.begin() + 4, low.end() - 4, [](char c) { return c >= '0' && c <= '9'; });
    };
    auto readAt = [](int dirFd, const std::string &name, Bytes &out) {
        // Non-blocking, so a pipe of a save's name can't hold the game's start; only a plain file is read.
        int fd = openat(dirFd, name.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0) return false;
        struct stat st;
        bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size <= (64 << 20);
        if (ok) {
            out.resize(size_t(st.st_size));
            ok = read(fd, out.data(), out.size()) == ssize_t(out.size());
        }
        close(fd);
        return ok;
    };
    // Writes under a fresh name, then gives it the name asked for: replacing what's there, or only if it's free.
    auto writeAt = [](int dirFd, const std::string &name, const Bytes &data, bool replace) {
        std::string tmp;
        int fd = -1;
        for (int k = 0; k < 100 && fd < 0; k++) {
            tmp = ".vndegen-import-" + std::to_string(getpid()) + "-" + std::to_string(k);
            fd = openat(dirFd, tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
        }
        if (fd < 0) return false;
        bool ok = write(fd, data.data(), data.size()) == ssize_t(data.size());
        ok = close(fd) == 0 && ok;
        if (ok) ok = replace ? renameat(dirFd, tmp.c_str(), dirFd, name.c_str()) == 0
                             : linkat(dirFd, tmp.c_str(), dirFd, name.c_str(), 0) == 0;
        if (!replace || !ok) unlinkat(dirFd, tmp.c_str(), 0);
        return ok;
    };

    bool failed = false;
    int rootFd = open(fs_.root().c_str(), O_RDONLY | O_DIRECTORY);
    if (rootFd < 0) return;
    struct Closer {
        std::vector<int> fds;
        ~Closer() {
            for (int fd : fds) close(fd);
        }
    } closer{{rootFd}};
    std::vector<Entry> top = listAt(rootFd, failed);
    std::string pcName = findFolder(top, "saves");
    std::string ownName = findFolder(top, lowerAscii(saveDir_).c_str());
    if (failed || pcName.empty()) return;
    int pcFd = openat(rootFd, pcName.c_str(), O_RDONLY | O_DIRECTORY);
    if (pcFd < 0) return;
    closer.fds.push_back(pcFd);
    // VNDegen's folder as it stands: a link, or one that can't be read, stops it.
    int ownFd = -1;
    std::vector<Entry> own;
    std::set<std::string> pending;  // lowercase names a run cut short listed as VNDegen's
    if (!ownName.empty()) {
        ownFd = openat(rootFd, ownName.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (ownFd < 0) return;
        closer.fds.push_back(ownFd);
        own = listAt(ownFd, failed);
        if (failed || !findFolder(own, kNote).empty()) return;
        Bytes list;
        if (!findFolder(own, kPending).empty()) {
            if (!readAt(ownFd, findFolder(own, kPending), list)) return;
            std::string text(list.begin(), list.end());
            for (size_t p = 0; p < text.size();) {
                size_t nl = text.find('\n', p);
                std::string line = text.substr(p, nl == std::string::npos ? std::string::npos : nl - p);
                if (!line.empty()) pending.insert(lowerAscii(line));
                p = nl == std::string::npos ? text.size() : nl + 1;
            }
        }
        for (const Entry &e : own)
            if (slot(e.name) && !pending.count(lowerAscii(e.name))) return;
    }
    std::string ownShotName = findFolder(own, "screenshot");
    std::vector<Entry> ownShots;
    if (!ownShotName.empty()) {
        int fd = openat(ownFd, ownShotName.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (fd < 0) return;
        closer.fds.push_back(fd);
        ownShots = listAt(fd, failed);
        if (failed) return;
    }
    // What to copy: each file VNDegen has no entry of that name for, read now, before anything is written.
    struct Copy {
        std::string name;  // under VNDegen's folder, or its screenshot folder
        bool shot;
        Bytes data;
    };
    std::vector<Copy> copies;
    // Reads one file to copy. A plain file that can't be read now leaves everything as it was, to try again next
    // time; a link, or anything but a plain file, is passed over.
    auto take = [&](int dirFd, const std::string &name, bool shot) {
        Copy c{name, shot, {}};
        if (readAt(dirFd, name, c.data)) {
            copies.push_back(std::move(c));
            return true;
        }
        struct stat st;
        bool plain = fstatat(dirFd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode) &&
                     st.st_size <= (64 << 20);
        if (plain)
            logf("the PC engine's saves can't all be read now (%s); VNDegen tries again next time", name.c_str());
        return !plain;
    };
    std::vector<Entry> pcEntries = listAt(pcFd, failed);
    for (const Entry &e : pcEntries) {
        std::string low = lowerAscii(e.name);
        bool wanted = slot(e.name) || low == "global.sav" || low == "envdata";
        if (e.folder || !wanted || !findFolder(own, low.c_str()).empty()) continue;
        if (!take(pcFd, e.name, false)) return;
    }
    std::string pcShotName = findFolder(pcEntries, "screenshot");
    if (!pcShotName.empty()) {
        int pcShotFd = openat(pcFd, pcShotName.c_str(), O_RDONLY | O_DIRECTORY);
        if (pcShotFd < 0) return;
        closer.fds.push_back(pcShotFd);
        for (const Entry &e : listAt(pcShotFd, failed)) {
            std::string low = lowerAscii(e.name);
            if (e.folder || low.size() <= 4 || low.compare(low.size() - 4, 4, ".bmp") != 0 ||
                !findFolder(ownShots, low.c_str()).empty())
                continue;
            if (!take(pcShotFd, e.name, true)) return;
        }
    }
    if (failed) return;
    if (copies.empty() && pending.empty()) return;
    if (ownFd < 0) {
        ownName = saveDir_;
        if (mkdirat(rootFd, ownName.c_str(), 0755) != 0 && errno != EEXIST) return;
        ownFd = openat(rootFd, ownName.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (ownFd < 0) return;
        closer.fds.push_back(ownFd);
    }
    int shotFd = -1;
    std::string shotName = ownShotName.empty() ? (pcShotName.empty() ? "screenshot" : pcShotName) : ownShotName;
    if (std::any_of(copies.begin(), copies.end(), [](const Copy &c) { return c.shot; })) {
        if (mkdirat(ownFd, shotName.c_str(), 0755) != 0 && errno != EEXIST) return;
        shotFd = openat(ownFd, shotName.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (shotFd < 0) return;
        closer.fds.push_back(shotFd);
    }
    // The list goes first, so what follows is VNDegen's own even if this run is cut short.
    std::string list;
    for (const std::string &name : pending) list += name + "\n";
    for (const Copy &c : copies) list += lowerAscii(c.shot ? shotName + "/" + c.name : c.name) + "\n";
    if (!writeAt(ownFd, kPending, Bytes(list.begin(), list.end()), true)) return;
    std::string ownPath = fs_.root() + "/" + ownName;
    for (const Copy &c : copies) {
        if (!writeAt(c.shot ? shotFd : ownFd, c.name, c.data, false) && errno != EEXIST) {
            logf("could not copy %s; VNDegen finishes copying the PC engine's saves next time", c.name.c_str());
            return;
        }
        casepath_changed((ownPath + "/" + (c.shot ? shotName + "/" : std::string()) + c.name).c_str());
    }
    if (renameat(ownFd, kPending, ownFd, kNote) == 0) casepath_changed((ownPath + "/" + kNote).c_str());
    logf("copied %zu files from the PC engine's saves folder into %s", copies.size(), ownName.c_str());
}

// The global variables' file: NScripter's gloval.sav, the PC Ponscripter engine's global.sav, the same inside.
std::string Engine::globalsName() const { return ponscripter_ ? "global.sav" : "gloval.sav"; }

void Engine::loadGlobals() {
    Bytes data;
    // Our menu preference, separate from the PC engine's undocumented envdata.
    if (readFile(fs_.hostPath(joinPath(saveDir_, "vndegen-text-speed.dat")), data) && data.size() == 1 && data[0] <= 2) {
        speedChoice_ = data[0];
        textSpeed_ = defaultSpeeds_[speedChoice_];
    }
    globalsOnDisk_.clear();
    if (globalOn_ && readFile(fs_.hostPath(joinPath(saveDir_, globalsName())), data)) {
        globalsOnDisk_ = data;
        size_t p = 0;
        for (size_t i = size_t(globalBorder_); i < num_.size() && p + 4 <= data.size(); i++) {
            num_[i] = int32_t(le32(&data[p]));
            p += 4;
            size_t end = p;
            while (end < data.size() && data[end]) end++;
            str_[i].assign(reinterpret_cast<const char *>(data.data()) + p, end - p);
            p = end + 1;
        }
    }
    // Logs: a decimal count and a newline, then each name in quotes, uppercase, every byte XOR 0x84.
    auto readLog = [&](const char *file, auto add) {
        Bytes d;
        if (!readFile(fs_.hostPath(joinPath(saveDir_, file)), d)) return;
        size_t p = 0;
        while (p < d.size() && d[p] != '\n') p++;
        while (p < d.size()) {
            while (p < d.size() && d[p] != '"') p++;
            size_t start = ++p;
            while (p < d.size() && d[p] != '"') p++;
            if (p > d.size()) break;
            std::string name;
            for (size_t k = start; k < p && k < d.size(); k++) name += char(d[k] ^ 0x84);
            if (!name.empty()) add(name);
            p++;
        }
    };
    if (fileLogOn_) {
        // The PC engine logs its default cursors and message history buttons as it starts.
        for (const char *f : {"uoncur.bmp", "uoffcur.bmp", "doncur.bmp", "doffcur.bmp", "cursor0.bmp", "cursor1.bmp"})
            noteFileUsed(f);
        readLog("NScrflog.dat", [&](const std::string &n) { noteFileUsed(n); });
    }
    if (labelLogOn_) {
        readLog("NScrllog.dat", [&](const std::string &n) {
            int idx = script_.labelIndex(lowerAscii(n));
            if (idx >= 0) noteLabelVisited(idx);
        });
        noteLabelVisited(script_.labelIndex("define"));
    }
    if (kidokuOn_) {
        // An existing file keeps its size; a new one is sized as the PC engine sizes it.
        if (!readFile(fs_.hostPath(joinPath(saveDir_, "kidoku.dat")), kidoku_) || kidoku_.empty())
            kidoku_.assign(script_.kidokuSize(), 0);
    }
}

void Engine::noteFileUsed(const std::string &file) {
    // Logged as the PC engine logs it: the file part of the tag, uppercase.
    std::string key = normalizePath(file);
    if (fileLog_.insert(key).second) fileLogOrder_.push_back(key);
}

void Engine::noteLabelVisited(int idx) {
    if (idx < 0) return;
    if (size_t(idx) >= labelLog_.size()) labelLog_.resize(script_.labels().size());
    if (!labelLog_[size_t(idx)]) {
        labelLog_[size_t(idx)] = true;
        labelLogOrder_.push_back(idx);
    }
}

void Engine::markRead(size_t pos) {
    if (!kidokuOn_ || pos / 8 >= kidoku_.size()) return;
    kidoku_[pos / 8] |= uint8_t(1u << (pos % 8));
}

bool Engine::isRead(size_t pos) const {
    return pos / 8 < kidoku_.size() && (kidoku_[pos / 8] >> (pos % 8) & 1);
}

static std::string upperAscii(std::string s) {
    for (size_t i = 0; i < s.size(); i += charLen(s, i))
        if (charLen(s, i) == 1) s[i] = char(toupper(uint8_t(s[i])));
    return s;
}

Bytes Engine::globalsFile() const {
    Bytes out;
    Writer w{out};
    for (size_t i = size_t(globalBorder_); i < num_.size(); i++) {
        w.i(num_[i]);
        w.s(str_[i]);
    }
    return out;
}

void Engine::saveGlobalsIfChanged() {
    if (!globalOn_ || defineMode_) return;
    Bytes out = globalsFile();
    if (out == globalsOnDisk_) return;
    std::string path = fs_.hostPath(joinPath(saveDir_, globalsName()));
    if (fs_.write(path, out.data(), out.size())) globalsOnDisk_ = std::move(out);
}

void Engine::saveSystemData() {
    if (globalOn_) {
        Bytes out = globalsFile();
        std::string path = fs_.hostPath(joinPath(saveDir_, globalsName()));
        if (fs_.write(path, out.data(), out.size())) globalsOnDisk_ = std::move(out);
        else logf("could not write %s", path.c_str());
    }
    auto writeLog = [&](const char *file, const std::vector<std::string> &names) {
        std::string out = std::to_string(names.size()) + "\n";
        for (const std::string &n : names) {
            out += '"';
            for (char c : upperAscii(n)) out += char(uint8_t(c) ^ 0x84);
            out += '"';
        }
        fs_.write(fs_.hostPath(joinPath(saveDir_, file)), out.data(), out.size());
    };
    if (fileLogOn_) {
        std::vector<std::string> names;
        for (const std::string &k : fileLogOrder_) {
            // A tag such as ":c;file" logs only its file part.
            size_t semi = k.find(';');
            names.push_back(k[0] == ':' && semi != std::string::npos ? k.substr(semi + 1) : k);
        }
        writeLog("NScrflog.dat", names);
    }
    if (labelLogOn_) {
        std::vector<std::string> names;
        for (int idx : labelLogOrder_) names.push_back(script_.labels()[size_t(idx)]);
        writeLog("NScrllog.dat", names);
    }
    if (kidokuOn_ && !kidoku_.empty())
        fs_.write(fs_.hostPath(joinPath(saveDir_, "kidoku.dat")), kidoku_.data(), kidoku_.size());
}

void Engine::noteTextLineStart() { noteStatementStart(true); }

// ---- commands ----

namespace {
using E = Engine;

void cmdSaveGame(E &e, const std::string &name) {
    int slot = e.readInt();
    std::string note;
    e.savegame2_ = name == "savegame2";
    if (e.savegame2_ && e.readComma()) note = e.readStr();
    e.saveGame(slot, note);
    e.savegame2_ = false;
}

void cmdLoadGame(E &e, const std::string &) { e.loadGame(e.readInt()); }

// saveon: saves follow the current statement again. saveoff: the savepoint stays at the saveoff.
void cmdSaveOn(E &e, const std::string &) {
    if (e.autoSaveOff_) return;
    e.saveOn_ = true;
    if (e.ponsSaves()) return;
    e.savepointLive_ = true;
}

void cmdSaveOff(E &e, const std::string &) {
    if (e.autoSaveOff_) return;
    if (e.savepointLive_ && !e.ponsSaves()) e.freezeSavepoint();
    e.saveOn_ = false;
}

void cmdSavePoint(E &e, const std::string &) { e.freezeSavepoint(); }

void cmdAutoSaveOff(E &e, const std::string &) {
    e.autoSaveOff_ = true;
    e.saveOn_ = false;
}

void cmdSaveFileExist(E &e, const std::string &) {
    E::VarRef v = e.readVar();
    e.readComma();
    E::SaveInfo info;
    e.setVar(v, e.readSaveInfo(e.readInt(), info) ? 1 : 0);
}

void cmdSaveTime(E &e, const std::string &) {
    int slot = e.readInt();
    E::SaveInfo info;
    bool ok = e.readSaveInfo(slot, info);
    int vals[4] = {ok ? info.month : 0, info.day, info.hour, info.minute};
    for (int i = 0; i < 4 && e.readComma(); i++) e.setVar(e.readVar(), vals[i]);
}

void cmdGetSaveStr(E &e, const std::string &) {
    E::VarRef v = e.readVar();
    e.readComma();
    E::SaveInfo info;
    e.readSaveInfo(e.readInt(), info);
    e.setVar(v, info.note);
}

// getscreenshot w,h keeps the screen scaled to w x h; savescreenshot writes it as a 24-bit BMP and forgets it,
// savescreenshot2 keeps it for more files, deletescreenshot forgets it.
void cmdGetScreenshot(E &e, const std::string &) {
    int w = e.readInt();
    e.readComma();
    int h = e.readInt();
    if (w <= 0 || h <= 0) return;
    e.composeFrame();
    const Image &f = e.frame_;
    Image shot(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            // Box-average the source area each target pixel covers.
            int x0 = x * f.w / w, x1 = std::max(x0 + 1, (x + 1) * f.w / w);
            int y0 = y * f.h / h, y1 = std::max(y0 + 1, (y + 1) * f.h / h);
            int r = 0, g = 0, b = 0, n = 0;
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++) {
                    uint32_t p = f.row(yy)[xx];
                    r += chR(p);
                    g += chG(p);
                    b += chB(p);
                    n++;
                }
            shot.row(y)[x] = rgba(r / n, g / n, b / n);
        }
    e.screenshot_ = std::make_shared<Image>(std::move(shot));
}

void cmdSaveScreenshot(E &e, const std::string &name) {
    std::string file = e.readStr();
    if (!e.screenshot_) return;
    const Image &img = *e.screenshot_;
    uint32_t stride = uint32_t(img.w * 3 + 3) & ~3u;
    Bytes out(54 + size_t(stride) * size_t(img.h), 0);
    auto put32 = [&](size_t at, uint32_t v) {
        for (int k = 0; k < 4; k++) out[at + size_t(k)] = uint8_t(v >> (8 * k));
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, uint32_t(out.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, uint32_t(img.w));
    put32(22, uint32_t(img.h));
    out[26] = 1;
    out[28] = 24;
    for (int y = 0; y < img.h; y++) {
        uint8_t *row = &out[54 + size_t(img.h - 1 - y) * stride];
        for (int x = 0; x < img.w; x++) {
            uint32_t p = img.row(y)[x];
            row[x * 3] = uint8_t(chB(p));
            row[x * 3 + 1] = uint8_t(chG(p));
            row[x * 3 + 2] = uint8_t(chR(p));
        }
    }
    // The PC Ponscripter engine writes it in its save folder (saves\screenshot\ss1.bmp for the Umineko games'
    // thumbnails), where images are also found.
    std::string path = e.ponscripter_ ? e.saveFilePath(file) : e.fs_.hostPath(file);
    if (!e.fs_.write(path, out.data(), out.size())) logf("could not write %s", path.c_str());
    // The image cache may hold an older picture of this name, such as a save thumbnail.
    e.forgetImage(file);
    if (name == "savescreenshot") e.screenshot_.reset();
}

void cmdDeleteScreenshot(E &e, const std::string &) { e.screenshot_.reset(); }

void cmdKidokuSkip(E &e, const std::string &) {
    e.kidokuSkip_ = true;
    e.kidokuOn_ = true;
}

}  // namespace

void registerSaveCommands(std::unordered_map<std::string, CommandFn> &t) {
    t["savegame"] = cmdSaveGame;
    t["savegame2"] = cmdSaveGame;
    t["loadgame"] = cmdLoadGame;
    t["saveon"] = cmdSaveOn;
    t["saveoff"] = cmdSaveOff;
    t["savepoint"] = cmdSavePoint;
    t["autosaveoff"] = cmdAutoSaveOff;
    t["savefileexist"] = cmdSaveFileExist;
    t["savetime"] = cmdSaveTime;
    t["getsavestr"] = cmdGetSaveStr;
    t["kidokuskip"] = cmdKidokuSkip;
    t["getscreenshot"] = cmdGetScreenshot;
    t["savescreenshot"] = cmdSaveScreenshot;
    t["savescreenshot2"] = cmdSaveScreenshot;
    t["deletescreenshot"] = cmdDeleteScreenshot;
}

}  // namespace vnns
