// SPDX-License-Identifier: GPL-3.0-or-later
#include "BusyNotice.h"

#include <memory>
#include <new>

#include "../i18n/Locale.h"
#include "../math/LongTask.h"
#include "StatusBar.h"

namespace ui::busynotice {

namespace {
constexpr int WIDTH = 320, SCREEN_H = 240;
constexpr uint32_t BACKGROUND = 0x1F2F47, TEXT = 0xFFFFFF, KEY = 0xF5B942;
lv_display_flush_cb_t g_flush = nullptr;

uint16_t blend(uint32_t from, uint32_t to, int a) {
    auto channel = [&](int shift) { const int f = from >> shift & 255, t = to >> shift & 255; return f + (t - f) * a / 255; };
    return static_cast<uint16_t>((channel(16) >> 3) << 11 | (channel(8) >> 2) << 5 | channel(0) >> 3);
}

// Returns the x after the text. Only ASCII.
int write(uint16_t* pixels, const lv_font_t* font, const char* s, int x, uint32_t color) {
    constexpr int SIDE = 32;
    alignas(LV_DRAW_BUF_ALIGN) uint8_t alpha[SIDE * SIDE];
    const int baseline = (HEIGHT - lv_font_get_line_height(font)) / 2 + lv_font_get_line_height(font) - font->base_line;
    for (; *s; ++s) {
        lv_font_glyph_dsc_t g{};
        if (!lv_font_get_glyph_dsc(font, &g, static_cast<uint8_t>(*s), static_cast<uint8_t>(s[1]))) continue;
        if (g.box_w && g.box_w <= SIDE && g.box_h <= SIDE) {
            lv_draw_buf_t buffer;
            const uint32_t stride = lv_draw_buf_width_to_stride(g.box_w, LV_COLOR_FORMAT_A8);
            if (stride * g.box_h <= sizeof(alpha) &&
                lv_draw_buf_init(&buffer, g.box_w, g.box_h, LV_COLOR_FORMAT_A8, stride, alpha, sizeof(alpha)) == LV_RESULT_OK &&
                lv_font_get_glyph_bitmap(&g, &buffer)) {
                for (int row = 0; row < g.box_h; ++row)
                    for (int col = 0; col < g.box_w; ++col) {
                        const int px = x + g.ofs_x + col, py = baseline - g.ofs_y - g.box_h + row;
                        const uint8_t a = buffer.data[row * stride + col];
                        if (a && px >= 0 && px < WIDTH && py >= 0 && py < HEIGHT) pixels[py * WIDTH + px] = blend(BACKGROUND, color, a);
                    }
            }
        }
        lv_font_glyph_release_draw_data(&g);
        x += g.adv_w;
    }
    return x;
}

void notice(bool visible) {
    lv_display_t* display = lv_display_get_default();
    if (!display || !g_flush) return;
    const lv_area_t area{0, SCREEN_H - HEIGHT, WIDTH - 1, SCREEN_H - 1};
    if (!visible) { lv_obj_invalidate_area(lv_screen_active(), &area); return; }
    const std::unique_ptr<uint16_t[]> pixels(new (std::nothrow) uint16_t[WIDTH * HEIGHT]);
    if (pixels && compose(pixels.get())) g_flush(display, &area, reinterpret_cast<uint8_t*>(pixels.get()));
}
}  // namespace

bool compose(uint16_t* pixels) {
    if (!pixels) return false;
    const uint16_t background = blend(BACKGROUND, BACKGROUND, 0);
    for (int i = 0; i < WIDTH * HEIGHT; ++i) pixels[i] = background;
    const bool spanish = numos::i18n::isSpanish(numos::i18n::productLocale);
    const lv_font_t* font = &lv_font_montserrat_12;
    write(pixels, font, spanish ? "Calculando..." : "Calculating...", 8, TEXT);
    const int x = write(pixels, font, "AC", 226, KEY);
    write(pixels, font, spanish ? " cancela" : " cancels", x, TEXT);
    return true;
}

void stopped() {
    StatusBar::showPassingNotice(numos::i18n::isSpanish(numos::i18n::productLocale) ? "Detenido" : "Stopped");
}

void install(lv_display_flush_cb_t flush) {
    g_flush = flush;
    numos::LongTask::notice = notice;
}

}  // namespace ui::busynotice
