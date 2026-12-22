#pragma once
#include <algorithm>
#include <cstdlib>
#include "font.h"

class Canvas {
public:
    static constexpr int width = 320;
    static constexpr int height = 170;
    void rect(int x, int y, int w, int h, uint16_t color) {
        const int left = std::max(0, x);
        const int right = std::min(int(width), x + w);
        if (left >= right) return;
        const uint16_t native = __builtin_bswap16(color);
        for (int row = std::max(0, y); row < std::min(int(height), y + h); ++row) {
            std::fill_n(pixels + row * width + left, right - left, native);
        }
    }

    void roundRect(int x, int y, int w, int h, int radius, uint16_t color) {
        radius = std::min(radius, std::min(w, h) / 2);
        rect(x, y + radius, w, h - 2 * radius, color);
        for (int row = 0; row < radius; ++row) {
            const int vertical = 2 * (radius - row) - 1;
            int reach = 0;
            for (; reach < radius; ++reach) {
                const int horizontal = 2 * reach + 1;
                if (horizontal * horizontal + vertical * vertical > 4 * radius * radius) break;
            }
            const int inset = radius - reach;
            rect(x + inset, y + row, w - 2 * inset, 1, color);
            rect(x + inset, y + h - row - 1, w - 2 * inset, 1, color);
        }
    }

    void line(int x, int y, int endX, int endY, uint16_t color) {
        const int dx = abs(endX - x);
        const int dy = -abs(endY - y);
        const int stepX = x < endX ? 1 : -1;
        const int stepY = y < endY ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            rect(x, y, 1, 1, color);
            if (x == endX && y == endY) break;
            const int doubledError = 2 * error;
            if (doubledError >= dy) {
                error += dy;
                x += stepX;
            }
            if (doubledError <= dx) {
                error += dx;
                y += stepY;
            }
        }
    }

    static int textWidth(const char* label, const fonts::Face& face) {
        int total = 0;
        for (; *label; ++label) {
            const auto code = static_cast<uint8_t>(*label);
            if (code >= face.first && code <= face.last) total += face.glyphs[code - face.first].advance;
        }
        return total;
    }

    void text(int x, int y, const char* label, uint16_t color, const fonts::Face& face = fonts::body) {
        for (; *label && x < width; ++label) {
            const auto code = static_cast<uint8_t>(*label);
            if (code < face.first || code > face.last) continue;
            const auto& glyph = face.glyphs[code - face.first];
            const uint8_t* alpha = face.alpha + glyph.offset;
            for (int row = 0; row < glyph.height; ++row) {
                for (int col = 0; col < glyph.width; ++col) {
                    const int index = row * glyph.width + col;
                    const uint8_t opacity = (index % 2 ? alpha[index / 2] : alpha[index / 2] >> 4) & 15;
                    if (opacity) plot(x + glyph.left + col, y + glyph.top + row, color, opacity);
                }
            }
            x += glyph.advance;
        }
    }

    uint16_t* pixels = nullptr;

    void plot(int x, int y, uint16_t color, uint8_t opacity) {
        if (unsigned(x) >= width || unsigned(y) >= height) return;
        auto& pixel = pixels[y * width + x];
        if (opacity == 15) {
            pixel = __builtin_bswap16(color);
            return;
        }
        const uint16_t below = __builtin_bswap16(pixel);
        const int inverse = 15 - opacity;
        const int red = ((color >> 11) * opacity + (below >> 11) * inverse + 7) / 15;
        const int green = (((color >> 5) & 63) * opacity + ((below >> 5) & 63) * inverse + 7) / 15;
        const int blue = ((color & 31) * opacity + (below & 31) * inverse + 7) / 15;
        pixel = __builtin_bswap16(uint16_t((red << 11) | (green << 5) | blue));
    }

};
