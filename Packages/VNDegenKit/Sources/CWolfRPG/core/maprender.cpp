#include "maprender.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>
#include <vector>

namespace wolf {

namespace {

// Tileset passability flags that change drawing.
constexpr uint32_t kAboveCharacters = 0x10;  // drawn over every character
constexpr uint32_t kHideBehind = 0x100;      // drawn over characters on its row or above it, under those below

// Frames each autotile animation frame stays on screen. The original engine under Wine changed frames every 324 ms
// on average.
constexpr uint64_t kAutotileFrameTicks = 20;

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

Blend blendFor(int blend) {
    switch (blend) {
        case 1: return Blend::Add;
        case 2: return Blend::Subtract;
        case 3: return Blend::Multiply;
        default: return Blend::Normal;
    }
}

}  // namespace

MapRenderer::MapRenderer(ImageCache &images, const Game &game) : images_(images), game_(game) {}

uint32_t MapRenderer::tileFlags(const Tileset &ts, int32_t value) const { return tilePassability(ts, value); }

void MapRenderer::drawTile(Canvas &canvas, const Tileset &ts, int32_t value, int x, int y, const DrawOptions &o) {
    int tile = game_.tileSize();
    if (value <= 0) return;
    if (value < 100000) {
        if (!base_) base_ = images_.get(ts.baseFile);
        if (base_->empty()) return;
        int cols = std::max(1, base_->w / tile);
        canvas.draw(*base_, {value % cols * tile, value / cols * tile, tile, tile},
                    {float(x), float(y), float(tile), float(tile)}, o);
        return;
    }
    // An autotile image is one tile wide per animation frame, with five variants stacked downwards. Each digit
    // picks the variant for one quarter, in the order top left, top right, bottom left, bottom right, and the
    // quarter comes from the same corner of that variant.
    int id = value / 100000;
    if (id < 2 || size_t(id - 2) >= autotiles_.size()) return;
    BitmapPtr &img = autotiles_[id - 2];
    if (!img) img = images_.get(ts.autotileFiles[id - 2]);
    if (img->empty()) return;
    int frames = std::max(1, img->w / tile);
    int frame = int(game_.frameCount() / kAutotileFrameTicks % uint64_t(frames));
    int half = tile / 2;
    int digits[4] = {value / 1000 % 10, value / 100 % 10, value / 10 % 10, value % 10};
    for (int q = 0; q < 4; q++) {
        int qx = q % 2 * half, qy = q / 2 * half;
        canvas.draw(*img, {frame * tile + qx, std::min(digits[q], 4) * tile + qy, half, half},
                    {float(x + qx), float(y + qy), float(half), float(half)}, o);
    }
}

// A character image holds one cell per animation pattern across and per direction down: down, left, right and
// up, then down-left, down-right, up-left and up-right when the game uses eight-direction images. A cell is drawn
// centred on its tile horizontally with its bottom on the tile's bottom edge.
void MapRenderer::drawCharacter(Canvas &canvas, const Tileset &ts, const Character &c, int camX, int camY) {
    if (c.opacity <= 0) return;
    int tile = game_.tileSize();
    int tx = int(std::lround(c.x * tile + c.shake.offset)) - camX, ty = int(std::lround(c.y * tile)) - camY - c.lift;
    DrawOptions o;
    o.opacity = float(std::min(c.opacity, 255)) / 255;
    o.blend = blendFor(c.blend);
    if (c.graphic.empty()) {
        drawTile(canvas, ts, c.chip, tx, ty, o);
        return;
    }
    BitmapPtr img = images_.get(c.graphic);
    if (img->empty()) return;
    const auto &settings = game_.gameDat().settings;
    bool eight = settings.size() > 1 && settings[1] == 8;
    int patterns = settings.size() > 7 && settings[7] == 5 ? 5 : 3;
    auto endsWith = [&](std::string_view tail) {
        if (c.graphic.size() < tail.size()) return false;
        for (size_t i = 0; i < tail.size(); i++)
            if (std::toupper(static_cast<unsigned char>(c.graphic[c.graphic.size() - tail.size() + i])) !=
                std::toupper(static_cast<unsigned char>(tail[i])))
                return false;
        return true;
    };
    int stops = endsWith("TX.png") ? patterns : endsWith("T.png") ? 1 : 0;
    int perBlock = patterns + stops;
    // An eight-direction image has two blocks of four rows side by side: down, left, right and up, then down left, down
    // right, up left and up right (the manual's material page).
    int cellW = img->w / (eight ? perBlock * 2 : perBlock), cellH = img->h / 4;
    if (cellW <= 0 || cellH <= 0) return;
    int row, block = 0;
    switch (c.direction) {
        case 4: row = 1; break;
        case 6: row = 2; break;
        case 8: row = 3; break;
        // Four-direction images show diagonal movement with the side views.
        case 1: row = eight ? 0 : 1; block = eight; break;
        case 3: row = eight ? 1 : 2; block = eight; break;
        case 7: row = eight ? 2 : 1; block = eight; break;
        case 9: row = eight ? 3 : 2; block = eight; break;
        default: row = 0; break;
    }
    int pattern = std::clamp(c.pattern, 0, patterns - 1);
    int col = stops == 0 ? pattern : c.moving ? stops + pattern : stops == 1 ? 0 : pattern;
    col += block * perBlock;
    canvas.draw(*img, {col * cellW, row * cellH, cellW, cellH},
                {float(tx + (tile - cellW) / 2), float(ty + tile - cellH), float(cellW), float(cellH)}, o);
}

void drawFog(Canvas &canvas, const Bitmap &image, const Fog &fog, int camX, int camY) {
    if (image.empty() || fog.opacity <= 0) return;
    auto wrap = [](int64_t v, int size) { return int((v % size + size) % size); };
    int startX = -wrap((fog.linked ? camX : 0) - fog.scrollX, image.w);
    int startY = -wrap((fog.linked ? camY : 0) - fog.scrollY, image.h);
    DrawOptions o;
    o.opacity = float(fog.opacity) / 255;
    o.blend = blendFor(fog.blend);
    const Bitmap &target = canvas.target();
    for (int y = startY; y < target.h; y += image.h)
        for (int x = startX; x < target.w; x += image.w) canvas.draw(image, float(x), float(y), o);
}

ShadowRects shadowRects(int imageW, int imageH, bool eight, int patterns, int direction, int pattern, int tile, int tileX,
                        int tileY) {
    static constexpr int eightRows[10] = {0, 0, 0, 1, 1, 0, 2, 2, 3, 3};
    static constexpr int fourRows[10] = {0, 1, 0, 2, 1, 0, 2, 1, 3, 2};
    int d = direction >= 1 && direction <= 9 ? direction : 2;
    bool diagonal = d == 1 || d == 3 || d == 7 || d == 9;
    int cellW = imageW / (eight ? patterns * 2 : patterns), cellH = imageH / 4;
    int col = std::clamp(pattern, 0, patterns - 1) + (eight && diagonal ? patterns : 0);
    int row = eight ? eightRows[d] : fourRows[d];
    return {{col * cellW, row * cellH, cellW, cellH}, tileX + (tile - cellW) / 2, tileY + tile - cellH};
}

void MapRenderer::drawShadow(Canvas &canvas, const Character &c, int camX, int camY) {
    if (c.opacity <= 0) return;
    std::string file = game_.shadowGraphic(c);
    if (file.empty()) return;
    BitmapPtr img = images_.get(file);
    if (img->empty()) return;
    const auto &settings = game_.gameDat().settings;
    bool eight = settings.size() > 1 && settings[1] == 8;
    int patterns = settings.size() > 7 && settings[7] == 5 ? 5 : 3;
    int tile = game_.tileSize();
    ShadowRects r = shadowRects(img->w, img->h, eight, patterns, c.direction, c.pattern, tile,
                                int(std::lround(c.x * tile)) - camX, int(std::lround(c.y * tile)) - camY);
    if (r.source.w <= 0 || r.source.h <= 0) return;
    DrawOptions o;
    o.opacity = float(std::min(c.opacity, 255)) / 255;
    canvas.draw(*img, r.source, {float(r.x), float(r.y), float(r.source.w), float(r.source.h)}, o);
}

void MapRenderer::draw(Canvas &canvas) {
    const Map *map = game_.map();
    if (!map || map->tileset < 0 || size_t(map->tileset) >= game_.tilesets().size()) return;
    const Tileset &ts = game_.tilesets()[map->tileset];
    base_.reset();
    autotiles_.assign(ts.autotileFiles.size(), nullptr);
    int tile = game_.tileSize();
    int camX = int(std::floor(game_.cameraX())), camY = int(std::floor(game_.cameraY()));
    int x0 = std::max(0, floorDiv(camX, tile)), y0 = std::max(0, floorDiv(camY, tile));
    int x1 = std::min(map->width - 1, floorDiv(camX + game_.screenWidth() - 1, tile));
    int y1 = std::min(map->height - 1, floorDiv(camY + game_.screenHeight() - 1, tile));

    // Characters and hide-behind tiles are drawn together, ordered by the bottom edge of what they stand on.
    struct Sprite {
        double feet;  // in map pixels
        const Character *chara = nullptr;
        int32_t value = 0;  // a tile, when chara is null
        int x = 0, y = 0;
    };
    struct Tile {
        int32_t value;
        int x, y;
    };
    std::vector<Sprite> sprites;
    std::vector<Tile> above;

    for (int layer = 0; layer < map->layers; layer++) {
        for (int ty = y0; ty <= y1; ty++) {
            for (int tx = x0; tx <= x1; tx++) {
                int32_t v = map->tile(layer, tx, ty);
                if (v <= 0 || v / 100000 == 1) continue;  // empty, or the empty autotile slot
                int sx = tx * tile - camX, sy = ty * tile - camY;
                uint32_t flags = tileFlags(ts, v);
                if (flags & kAboveCharacters) above.push_back({v, sx, sy});
                // After the characters standing on its row, before those below it.
                else if (flags & kHideBehind) sprites.push_back({(ty + 1) * double(tile) + 0.5, nullptr, v, sx, sy});
                else drawTile(canvas, ts, v, sx, sy);
            }
        }
    }

    std::vector<const Character *> top;
    for (const Character *c : game_.characters()) {
        if (!c->visible || (c->graphic.empty() && c->chip <= 0)) continue;
        if (c->above) top.push_back(c);
        else sprites.push_back({(c->y + 1) * tile, c});
    }
    std::stable_sort(sprites.begin(), sprites.end(), [](const Sprite &a, const Sprite &b) { return a.feet < b.feet; });
    for (auto &s : sprites) {
        if (s.chara) {
            drawShadow(canvas, *s.chara, camX, camY);
            drawCharacter(canvas, ts, *s.chara, camX, camY);
        } else {
            drawTile(canvas, ts, s.value, s.x, s.y);
        }
    }
    for (auto &t : above) drawTile(canvas, ts, t.value, t.x, t.y);
    for (const Character *c : top) {
        drawShadow(canvas, *c, camX, camY);
        drawCharacter(canvas, ts, *c, camX, camY);
    }
    if (auto fog = game_.fog()) drawFog(canvas, *images_.get(fog->file), *fog, camX, camY);
}

}  // namespace wolf
