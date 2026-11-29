// Draws the current map: its three tile layers, autotiles, and the characters on it, in Wolf's layering order.
#pragma once

#include "canvas.h"
#include "game.h"
#include "images.h"

#include <cstdint>
#include <vector>

namespace wolf {

struct ShadowRects {
    RectI source;
    int x = 0, y = 0;
};

ShadowRects shadowRects(int imageW, int imageH, bool eight, int patterns, int direction, int pattern, int tile, int tileX,
                        int tileY);

void drawFog(Canvas &canvas, const Bitmap &image, const Fog &fog, int camX, int camY);

class MapRenderer {
public:
    MapRenderer(ImageCache &images, const Game &game);
    void draw(Canvas &canvas);

private:
    // Tile values: 0 is empty, 1 to 99999 index the tileset's base image, and 100000 or more are autotiles.
    void drawTile(Canvas &canvas, const Tileset &ts, int32_t value, int x, int y, const DrawOptions &o = {});
    void drawCharacter(Canvas &canvas, const Tileset &ts, const Character &c, int camX, int camY);
    void drawShadow(Canvas &canvas, const Character &c, int camX, int camY);
    uint32_t tileFlags(const Tileset &ts, int32_t value) const;

    ImageCache &images_;
    const Game &game_;
    BitmapPtr base_;
    std::vector<BitmapPtr> autotiles_;
};

}  // namespace wolf
