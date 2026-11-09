// The real camera hooks and presentation math on synthetic projection objects: no game files or GPU.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/hle/widescreen.c"
#include "../runtime/nvn/output_scale.h"

Settings g_settings;
int g_game_version = 190;
static bool title, menu, touch;
static uint64_t frame = 100, scene = 100;
bool framepace_on_title(void) { return title; }
bool framepace_in_menu(void) { return menu; }
bool framepace_on(void) { return true; }
int framepace_target(void) { return 30; }
uint64_t renderer_present_count(void) { return frame; }
uint64_t vk_scene_frame(void) { return scene; }
bool touch_hud_top(void) { return touch; }

static void check_close(float a, float b, int line) {
    if (fabsf(a - b) >= 0.0001f || !isfinite(a)) {
        fprintf(stderr, "line %d: got %g, wanted %g\n", line, a, b);
        assert(false);
    }
}
#define close_to(a, b) check_close((a), (b), __LINE__)
static float as_float(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static void projection(float p[64], float shape) {
    memset(p, 0, 64 * sizeof *p);
    p[0x98 / 4] = 1; p[0x9c / 4] = 25000;
    p[0xa0 / 4] = 0.872664626f;
    p[0xac / 4] = tanf(p[0xa0 / 4] * 0.5f);
    p[0xb0 / 4] = 16.0f / 9.0f;
    widescreen_reset();
    g_settings.aspect = ASPECT_UNLOCKED;
    widescreen_set_shape(shape);
    widescreen_set_factor(shape);
}

int main(void) {
    float p[64];
    const float base = 16.0f / 9.0f, tan_y = tanf(0.872664626f * 0.5f);
    const float shapes[] = {1, 1.5f, (4.0f / 3.0f) / base, 1.0f / base, 9.0f / 16 / base};
    for (unsigned i = 0; i < sizeof shapes / sizeof *shapes; i++) {
        float g = shapes[i];
        projection(p, g);
        for (int repeat = 0; repeat < 3; repeat++) {
            p[0xb0 / 4] = base;  // the game sets it again before rebuilding, but does not reset the cached tan
            rt_persp_update((uintptr_t)p);
            close_to(p[0xb0 / 4], base * g);
            close_to(as_float(rt_persp_aspect((uintptr_t)p)), base * g);
            close_to(p[0xac / 4], g < 1 ? tan_y / g : tan_y);
            // Narrow: the same horizontal field of view, and more vertical view. Wide: the old fixed vertical FOV.
            close_to(1 / (p[0xac / 4] * p[0xb0 / 4]), g < 1 ? 1 / (tan_y * base) : 1 / (tan_y * base * g));
        }
        close_to(as_float(rt_aspect_bits(0)), base * g);
        if (g < 1) close_to(widescreen_hud_shift(515, -245), 0);
        if (g > 1) close_to(widescreen_hud_shift(515, -245), 640 * (g - 1));
        OutScale o;
        output_scale(1920 * g, 1080, true, 1, 1, &o);
        close_to(o.shape, g);
        close_to(o.vw, 1920 * g); close_to(o.vh, 1080);
        title = true;
        float crop[4]; double x = 0, y = 0, w = 1920 * g, h = 1080;
        widescreen_present_crop(frame, g, crop, &x, &y, &w, &h);
        close_to(w / h, base);
        close_to(crop[2], g > 1 ? 1 / g : 1);
        close_to(crop[3], g < 1 ? g : 1);
        title = false;
        projection(p, g);
        g_settings.aspect = ASPECT_ORIGINAL;
        rt_persp_update((uintptr_t)p);
        close_to(p[0xb0 / 4], base); close_to(p[0xac / 4], tan_y);
    }
    projection(p, 0.75f);
    p[0xb0 / 4] = 1;
    rt_persp_update((uintptr_t)p);
    close_to(p[0xb0 / 4], 1); close_to(p[0xac / 4], tan_y);
    // Resizing from narrow to wide / 16:9 must not leave the enlarged vertical field of view behind.
    projection(p, 0.75f);
    rt_persp_update((uintptr_t)p);
    widescreen_set_shape(1.5f); p[0xb0 / 4] = base;
    rt_persp_update((uintptr_t)p);
    close_to(p[0xb0 / 4], base * 1.5f); close_to(p[0xac / 4], tan_y);
    widescreen_set_shape(0.75f); p[0xb0 / 4] = base;
    rt_persp_update((uintptr_t)p);
    widescreen_set_shape(1); p[0xb0 / 4] = base;
    rt_persp_update((uintptr_t)p);
    close_to(p[0xb0 / 4], base); close_to(p[0xac / 4], tan_y);
    // Both layout cameras: the hooked one is already Vert+, a private 16:9 camera still needs the band correction.
    float g = (4.0f / 3.0f) / base;
    projection(p, g); rt_persp_update((uintptr_t)p);
    touch = true; widescreen_minimap_seen();
    for (int own = 0; own < 2; own++) {
        float m[140] = {0};
        m[0] = 2.0f / 1280; m[5] = 2.0f / 720 * (own ? 1 : g);
        m[19] = 515; m[23] = -245;
        widescreen_narrow_ui(m, true);
        close_to(m[5], 2.0f / 720 * g); close_to(m[19], 515); close_to(m[23], 245);
        memset(m, 0, sizeof m);
        m[0] = 2.0f / 1280; m[5] = 2.0f / 720 * (own ? 1 : g); m[15] = 2;
        m[3] = 515.0f / 640 * m[15]; m[7] = -245.0f / 360 * (own ? 1 : g) * m[15];
        widescreen_narrow_ui(m, false);
        close_to(m[5], 2.0f / 720 * g); close_to(m[7] / m[15], 245.0f / 360 * g);
    }
    float x, y, radius, w = 1920 * g, h = 1080;
    assert(widescreen_minimap_at(w, h, &x, &y, &radius));
    close_to(x, w * 0.5f + 515 * w / 1280); close_to(y, h * 0.5f - 245 * w / 1280);
    close_to(radius, 105 * w / 1280);
    puts("widescreen: Vert+, repeated rebuilds and resize, wide/16:9 unchanged, HUD panes/text/touch, title bars, output scale passed");
    return 0;
}
