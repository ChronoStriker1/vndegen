#include "ui.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "sjis.h"

namespace neko {

std::vector<std::string> words(const std::string &line) {
    std::vector<std::string> out;
    std::istringstream in(line);
    std::string word;
    while (in >> word) out.push_back(word);
    return out;
}

std::string flipPicture(const std::string &first, int index) {
    size_t dot = first.rfind('.');
    if (dot == std::string::npos || dot < 3) return first;
    char digits[8];
    std::snprintf(digits, sizeof digits, "%03d", index);
    return first.substr(0, dot - 3) + digits + first.substr(dot);
}

namespace {

int number(const std::string &s) { return std::atoi(s.c_str()); }

// "1,2,3" as numbers.
std::vector<int> numbers(const std::string &s) {
    std::vector<int> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, ',');) out.push_back(number(part));
    return out;
}

std::string withoutComment(const std::string &line) {
    auto at = line.find("//");
    return at == std::string::npos ? line : line.substr(0, at);
}

// `56,690` into two numbers.
bool pair(const std::string &s, int &a, int &b) {
    auto comma = s.find(',');
    if (comma == std::string::npos) return false;
    a = number(s.substr(0, comma));
    b = number(s.substr(comma + 1));
    return true;
}

// A picture at PERCENT of its size, each new pixel the mean of the area it covers, so 50 averages each 2 by 2 block.
// Colour is weighted by alpha, so a clear pixel's colour doesn't bleed into its neighbours.
ImageRef scaled(const Image &from, int percent) {
    auto to = std::make_shared<Image>();
    to->w = std::max(1, (from.w * percent + 50) / 100);
    to->h = std::max(1, (from.h * percent + 50) / 100);
    to->opaque = from.opaque;
    to->rgba.resize(size_t(to->w) * to->h * 4);
    // Along one axis, the source pixels each new pixel covers and how much of each.
    struct Span { int first; std::vector<float> weights; };
    auto spans = [](int from, int to) {
        std::vector<Span> out(to);
        double step = double(from) / to;
        for (int i = 0; i < to; i++) {
            double a = i * step, b = std::min(double(from), (i + 1) * step);
            int first = std::min(from - 1, int(a)), last = std::min(from - 1, int(std::ceil(b)) - 1);
            out[i].first = first;
            for (int s = first; s <= std::max(first, last); s++)
                out[i].weights.push_back(float(std::max(1e-6, std::min(b, double(s + 1)) - std::max(a, double(s)))));
        }
        return out;
    };
    auto across = spans(from.w, to->w), down = spans(from.h, to->h);
    for (int y = 0; y < to->h; y++) {
        for (int x = 0; x < to->w; x++) {
            float sum[3] = {0, 0, 0}, alpha = 0, area = 0;
            for (size_t j = 0; j < down[y].weights.size(); j++) {
                const uint8_t *row = &from.rgba[(size_t(down[y].first + int(j)) * from.w + across[x].first) * 4];
                for (size_t i = 0; i < across[x].weights.size(); i++, row += 4) {
                    float weight = down[y].weights[j] * across[x].weights[i], covered = weight * row[3];
                    for (int c = 0; c < 3; c++) sum[c] += covered * row[c];
                    alpha += covered;
                    area += weight;
                }
            }
            uint8_t *out = &to->rgba[(size_t(y) * to->w + x) * 4];
            for (int c = 0; c < 3; c++) out[c] = alpha > 0 ? uint8_t(std::lround(sum[c] / alpha)) : 0;
            out[3] = uint8_t(std::lround(alpha / area));
        }
    }
    return to;
}

std::string expandBlocks(const char *table, const std::function<void(const std::string &)> &warn) {
    std::map<std::string, std::vector<std::string>> blocks;
    std::vector<std::string> out;
    std::istringstream in(table);
    std::string line, current;
    while (std::getline(in, line)) {
        auto w = words(line);
        if (!current.empty()) {
            if (!w.empty() && w[0] == "endblock") current.clear();
            else blocks[current].push_back(line);
            continue;
        }
        if (w.size() >= 2 && w[0] == "block") {
            current = w[1];
            blocks[current].clear();
        } else {
            out.push_back(line);
        }
    }
    std::string expanded;
    auto emit = [&](auto &self, const std::vector<std::string> &lines, int depth) -> void {
        if (depth > 8) return;
        for (const std::string &l : lines) {
            auto w = words(l);
            if (w.size() >= 2 && w[0] == "use") {
                if (auto it = blocks.find(w[1]); it != blocks.end()) self(self, it->second, depth + 1);
                else warn("Menu table names a missing block: " + w[1]);
            } else {
                expanded += l;
                expanded += '\n';
            }
        }
    };
    emit(emit, out, 0);
    return expanded;
}

}  // namespace

void drawPicture(Canvas &out, const Picture &p, float towardX, float towardY) {
    if (!p.image) return;
    if (p.turn != 0) {
        drawImage(out, *p.image, float(p.x) + float(p.image->w) * 0.5f, float(p.y) + float(p.image->h) * 0.5f, 1, 1, p.angle, p.alpha);
        return;
    }
    if (p.scroll != 0 && p.image->w > 0) {
        int w = p.image->w, from = int(std::floor(std::fmod(float(p.x) + p.shift, float(w))));
        if (from > 0) from -= w;
        for (int x = from; x < out.w; x += w) drawPart(out, *p.image, x, p.y, 0, 0, w, p.image->h, p.alpha);
        return;
    }
    if (p.flip != 0) {
        float across = std::cos(p.angle);
        if (std::abs(across) * float(p.image->w) >= 1) drawImage(out, *p.image, float(p.x) + float(p.image->w) * 0.5f, float(p.y) + float(p.image->h) * 0.5f, across, 1, 0, p.alpha);
        return;
    }
    if (p.followX != 0 || p.followY != 0) {
        drawShifted(out, *p.image, float(p.x) - p.followX * towardX, float(p.y) - p.followY * towardY, p.alpha);
        return;
    }
    if (p.partW > 0 && p.partH > 0) {
        drawPart(out, *p.image, p.x, p.y, p.partX, p.partY, p.partW, p.partH, p.alpha);
        return;
    }
    int w = p.image->w / std::max(1, p.cols), h = p.image->h / std::max(1, p.rows);
    drawPart(out, *p.image, p.x, p.y, p.column * w, p.row * h, w, h, p.alpha);
}

void drawButton(Canvas &out, const Button &b, ButtonState state, bool withHelp) {
    if (!b.sheet) return;
    int row = state == StateNormal ? b.normalRow : state == StateHover ? b.hoverRow : int(state);
    row = std::min(row, b.rows - 1);
    drawPart(out, *b.sheet, b.x, b.y, b.column * b.cellW(), row * b.cellH(), b.cellW(), b.cellH(), 1);
    if (withHelp || state == StateHover || state == StateSelectedHover) drawButtonHelp(out, b);
}

void drawButtonHelp(Canvas &out, const Button &b) {
    if (!b.help) return;
    int w = b.help->w / b.helpCols, h = b.help->h / b.helpRows;
    drawPart(out, *b.help, b.helpX, b.helpY, b.helpColumn * w, b.helpRow * h, w, h, 1);
}

std::map<std::string, Screen> parseScreens(const char *table, Images &images, const std::function<void(const std::string &)> &warn) {
    std::map<std::string, Screen> screens;
    Screen *screen = nullptr;
    std::istringstream in(expandBlocks(table, warn));
    std::string line;
    auto image = [&](const std::string &path) {
        ImageRef ref = images.get(path);
        if (!ref) warn("Menu table names a missing picture: " + path);
        return ref;
    };
    while (std::getline(in, line)) {
        auto w = words(line);
        if (w.empty() || w[0][0] == '#') continue;
        if (w[0] == "screen" && w.size() >= 2) {
            screen = &screens[w[1]];
            screen->name = w[1];
        } else if (!screen) {
            continue;
        } else if (w[0] == "pic" && w.size() >= 4) {
            Picture p;
            p.dim = w[1] == "dim";
            p.image = p.dim ? nullptr : image(w[1]);
            p.x = number(w[2]);
            p.y = number(w[3]);
            size_t at = 4;
            int scale = 100;
            if (w.size() >= 8 && (std::isdigit(uint8_t(w[4][0])) || w[4][0] == '-')) {
                p.cols = number(w[4]);
                p.rows = number(w[5]);
                p.column = number(w[6]);
                p.row = number(w[7]);
                at = 8;
            }
            while (at < w.size()) {
                bool *flag = w[at] == "random" ? &p.randomAlways : w[at] == "overdim" ? &p.overDim : w[at] == "underwindow" ? &p.underWindow : nullptr;
                if (flag) {
                    *flag = true;
                    at++;
                    continue;
                }
                if (at + 1 >= w.size()) break;
                const std::string &key = w[at], &value = w[at + 1];
                if (key == "alpha") p.alpha = float(number(value)) / 256;  // of 256
                else if (key == "tab") p.tab = number(value);              // only on that tab of a gallery
                else if (key == "stage") p.stage = number(value);
                else if (key == "group") p.group = value;
                else if (key == "blink") p.blinkMs = number(value);
                else if (key == "turn") p.turn = std::strtof(value.c_str(), nullptr);
                else if (key == "scroll") p.scroll = std::strtof(value.c_str(), nullptr);
                else if (key == "flip") p.flip = std::strtof(value.c_str(), nullptr);
                else if (key == "scale") scale = number(value);
                else if (key == "rise") {
                    std::istringstream in(value);
                    for (std::string point; std::getline(in, point, ',');)
                        if (auto colon = point.find(':'); colon != std::string::npos)
                            p.rise.push_back({number(point.substr(0, colon)), number(point.substr(colon + 1))});
                }
                else if (key == "if") p.needs = numbers(value);
                else if (key == "ifread") p.ifRead = value;
                else if (key == "unlessread") p.unlessRead = value;
                else if (key == "ifhover" || key == "unlesshover") {
                    std::istringstream in(value);
                    for (std::string action; std::getline(in, action, ',');) (key == "ifhover" ? p.ifHover : p.unlessHover).push_back(action);
                }
                else if ((key == "move" || key == "clamp" || key == "fadein" || key == "fadeout") && at + 2 < w.size()) {
                    const std::string &second = w[at + 2];
                    if (key == "move") {
                        p.moveFrom = number(value);
                        p.speed = std::strtof(second.c_str(), nullptr);
                    } else if (key == "clamp") {
                        p.clampTop = number(value);
                        p.clampBottom = number(second);
                    } else if (key == "fadein") {
                        p.fadeInAt = number(value);
                        p.fadeInMs = number(second);
                    } else {
                        p.fadeOutAt = number(value);
                        p.fadeOutMs = number(second);
                    }
                    at++;
                }
                else if (key == "pickby") p.pickBy = number(value);
                else if (key == "randomif") p.randomIf = numbers(value);
                else if (key == "more") {
                    p.variants = {p.image};
                    std::istringstream files(value);
                    for (std::string file; std::getline(files, file, ',');) p.variants.push_back(image(file));
                }
                else if (key == "part" && at + 4 < w.size()) {
                    p.partX = number(value);
                    p.partY = number(w[at + 2]);
                    p.partW = number(w[at + 3]);
                    p.partH = number(w[at + 4]);
                    at += 3;
                }
                else if (key == "follow" && at + 2 < w.size()) {
                    p.followX = std::strtof(value.c_str(), nullptr);
                    p.followY = std::strtof(w[at + 2].c_str(), nullptr);
                    at++;
                }
                at += 2;
            }
            if (p.turn != 0 || p.scroll != 0) screen->turning = true;
            if (p.flip != 0) screen->flips = true;
            if (scale > 0 && scale != 100) {
                if (p.image) p.image = scaled(*p.image, scale);
                for (ImageRef &variant : p.variants)
                    if (variant) variant = scaled(*variant, scale);
            }
            screen->pictures.push_back(p);
        } else if (w[0] == "button" && w.size() >= 8) {
            Button b;
            b.action = w[1];
            b.sheet = image(w[2]);
            b.x = number(w[3]);
            b.y = number(w[4]);
            b.cols = number(w[5]);
            b.rows = number(w[6]);
            b.column = number(w[7]);
            for (size_t i = 8; i < w.size(); i++) {
                if (w[i] == "toggle") b.toggle = true;
                if (w[i] == "stage" && i + 1 < w.size()) b.stage = number(w[++i]);
                if (w[i] == "group" && i + 1 < w.size()) b.group = w[++i];
                if (w[i] == "if" && i + 1 < w.size()) b.needs = numbers(w[++i]);
                if (w[i] == "ifread" && i + 1 < w.size()) b.ifRead = w[++i];
                if (w[i] == "unlessread" && i + 1 < w.size()) b.unlessRead = w[++i];
                if (w[i] == "swap") {  // this sheet's first row is the hovered look
                    b.normalRow = 1;
                    b.hoverRow = 0;
                }
                if (w[i] == "help" && i + 7 < w.size()) {
                    b.help = image(w[i + 1]);
                    b.helpX = number(w[i + 2]);
                    b.helpY = number(w[i + 3]);
                    b.helpCols = number(w[i + 4]);
                    b.helpRows = number(w[i + 5]);
                    b.helpColumn = number(w[i + 6]);
                    b.helpRow = number(w[i + 7]);
                    i += 7;
                }
                if (w[i] == "disc" && i + 2 < w.size()) {
                    b.disc = image(w[i + 1]);
                    b.discPath = normalizedPath(w[i + 1]);
                    b.discSpeed = std::strtof(w[i + 2].c_str(), nullptr);
                    b.discX = b.helpX;
                    b.discY = b.helpY;
                    i += 2;
                }
            }
            screen->buttons.push_back(b);
        } else {
            if (w[0] == "drift" && !screen->settings.count("drift")) {
                Picture marker;
                marker.drift = true;
                screen->pictures.push_back(marker);
            }
            screen->settings.emplace(w[0], std::vector<std::string>(w.begin() + 1, w.end()));
            screen->lines.push_back(w);
        }
    }
    return screens;
}

MessageButtons parseMessageButtons(const std::vector<uint8_t> &ini, Images &images) {
    MessageButtons out;
    std::string text = sjis::toUtf8(std::string(ini.begin(), ini.end()));
    std::istringstream in(text);
    std::string line;
    std::vector<std::string> fields;
    std::string group, action;
    auto finish = [&] {
        // File, type, position, sheet size, five cell positions, help file, help position, help size, help cell, help style.
        if (fields.size() < 12 || action.empty()) return;
        Button b;
        b.action = action;
        b.sheet = images.get(fields[0]);
        if (!b.sheet) return;
        b.toggle = number(fields[1]) == 2;
        pair(fields[2], b.x, b.y);
        pair(fields[3], b.cols, b.rows);
        int row = 0;
        pair(fields[4], b.column, row);
        // A patched file could give anything here, and drawing divides by these.
        if (b.cols <= 0 || b.rows <= 0 || b.column < 0 || b.column >= b.cols) return;
        size_t help = 9;
        auto has = [&](size_t at, char c) { return fields[at].find(c) != std::string::npos; };
        if (fields.size() >= 21 && has(16, '.') && has(10, ',') && has(17, ',') && !has(13, ',') && !has(14, ',') && !has(15, ',')) {
            b.disc = images.get(fields[9]);
            b.discPath = normalizedPath(fields[9]);
            pair(fields[10], b.discX, b.discY);
            pair(fields[11], b.discCols, b.discRows);
            pair(fields[12], b.discColumn, b.discRow);
            int axis = number(fields[14]);
            b.discAxis = axis >= 1 && axis <= 3 ? axis : 3;
            b.discSpeed = float(number(fields[15])) * 60 / 1000;
            if (b.discCols <= 0 || b.discRows <= 0 || b.discColumn < 0 || b.discRow < 0 || b.discColumn >= b.discCols || b.discRow >= b.discRows) b.disc = nullptr;
            help = 16;
        }
        b.help = images.get(fields[help]);
        pair(fields[help + 1], b.helpX, b.helpY);
        if (fields.size() > help + 3) {
            pair(fields[help + 2], b.helpCols, b.helpRows);
            pair(fields[help + 3], b.helpColumn, b.helpRow);
        }
        if (b.helpCols <= 0 || b.helpRows <= 0 || b.helpColumn < 0 || b.helpRow < 0 || b.helpColumn >= b.helpCols || b.helpRow >= b.helpRows) b.help = nullptr;
        (group == "under" ? out.under : out.inner).push_back(b);
    };
    while (std::getline(in, line)) {
        auto w = words(withoutComment(line));
        if (w.empty()) continue;
        if (w[0] == "##") {
            finish();
            fields.clear();
            action.clear();
        } else if (w[0][0] == '#') {
            group = w[0].substr(1);
            action = w.size() > 1 ? w[1] : "";
            fields.clear();
        } else if (!action.empty()) {
            fields.push_back(w[0]);
        }
    }
    return out;
}

}  // namespace neko
