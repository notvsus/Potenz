/**
 * @file potenz_ui.h
 * Shared Potenz visual language: quiet geometry, one-pixel detail and eased motion.
 *
 * Header-only on purpose: these helpers are internal to firmware views and do not
 * change the application SDK or the menu-style plugin ABI.
 */
#pragma once

#include <gui/canvas.h>
#include <furi.h>
#include <stdint.h>
#include <stdbool.h>

#define POTENZ_UI_FRAME_MS     80
#define POTENZ_UI_ACCENT_WIDTH 3

static inline uint8_t potenz_ui_frame(void) {
    return (furi_get_tick() / furi_ms_to_ticks(POTENZ_UI_FRAME_MS)) & 0xFF;
}

/* A tiny integer ease-out. step is 0..8, result is 8..0. */
static inline int32_t potenz_ui_ease_out(uint8_t step) {
    if(step > 8) step = 8;
    return ((8 - step) * (8 - step) + 7) / 8;
}

static inline void potenz_ui_draw_mark(Canvas* canvas, int32_t x, int32_t y, uint8_t frame) {
    canvas_draw_rframe(canvas, x, y, 25, 25, 4);
    canvas_draw_rframe(canvas, x + 2, y + 2, 21, 21, 3);

    /* Geometric P: the same mark is used by the launcher and dashboard. */
    canvas_draw_box(canvas, x + 7, y + 6, 3, 13);
    canvas_draw_box(canvas, x + 10, y + 6, 5, 3);
    canvas_draw_box(canvas, x + 10, y + 11, 5, 3);
    canvas_draw_box(canvas, x + 14, y + 8, 3, 4);

    /* One travelling scan line gives motion without visual noise. */
    const int32_t scan_y = y + 4 + (frame % 17);
    canvas_draw_line(canvas, x + 3, scan_y, x + 5, scan_y);
    canvas_draw_line(canvas, x + 19, scan_y, x + 21, scan_y);
}

static inline void potenz_ui_draw_spinner(Canvas* canvas, int32_t cx, int32_t cy, uint8_t frame) {
    static const int8_t points[8][2] = {
        {0, -8}, {6, -6}, {8, 0}, {6, 6}, {0, 8}, {-6, 6}, {-8, 0}, {-6, -6}};
    for(uint8_t i = 0; i < 8; i++) {
        const uint8_t phase = (i + frame / 2) & 7;
        if(phase < 3) {
            canvas_draw_disc(canvas, cx + points[i][0], cy + points[i][1], phase == 0 ? 2 : 1);
        } else {
            canvas_draw_dot(canvas, cx + points[i][0], cy + points[i][1]);
        }
    }
}

static inline void potenz_ui_draw_battery(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width,
    uint8_t percent,
    bool charging,
    uint8_t frame) {
    if(width < 12) return;
    if(percent > 100) percent = 100;
    canvas_draw_rframe(canvas, x, y, width, 7, 2);
    canvas_draw_box(canvas, x + width, y + 2, 2, 3);
    int32_t fill = ((width - 4) * percent) / 100;
    if(charging && fill > 2) {
        /* A single bright gap moves through the charge bar. */
        canvas_draw_box(canvas, x + 2, y + 2, fill, 3);
        const int32_t gap = x + 2 + (frame % (fill > 0 ? fill : 1));
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_line(canvas, gap, y + 2, gap, y + 4);
        canvas_set_color(canvas, ColorBlack);
    } else if(fill > 0) {
        canvas_draw_box(canvas, x + 2, y + 2, fill, 3);
    }
}

static inline void potenz_ui_draw_focus(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t height,
    uint8_t frame) {
    canvas_draw_rbox(canvas, x, y, width, height, 3);
    /* The three-pixel focus rail gently breathes; no full-screen flashing. */
    if((frame & 7) < 4) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x + 2, y + 4, 1, height - 8);
        canvas_set_color(canvas, ColorBlack);
    }
}

static inline void
    potenz_ui_draw_activity_dots(Canvas* canvas, int32_t x, int32_t y, uint8_t frame) {
    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t phase = (frame + i * 2) % 8;
        if(phase < 4) {
            canvas_draw_disc(canvas, x + i * 4, y, 1);
        } else {
            canvas_draw_dot(canvas, x + i * 4, y);
        }
    }
}
