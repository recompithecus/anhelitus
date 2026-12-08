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
bool framepace_menu_screens_only(void) { return false; }  // (an item popup: not tested here)
bool framepace_on(void) { return true; }
int framepace_target(void) { return 30; }
uint64_t renderer_present_count(void) { return frame; }
uint64_t vk_scene_frame(void) { return scene; }
bool vk_low_ram(void) { return false; }
int fps_mode_now(void) { return 1; }
void rt_coop_persp(uint64_t proj) { (void)proj; }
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
    const float max_tan = tanf(SCENE_MAX_FOVY_DEG * (3.141592654f / 360.0f));
    const float shapes[] = {1, 1.0f - 0.0001f, 1.0f + 0.0001f, 1.5f, (4.0f / 3.0f) / base, 1.0f / base, 0.75f / base, 9.0f / 16 / base, 0.4f / base};
    for (unsigned i = 0; i < sizeof shapes / sizeof *shapes; i++) {
        float g = shapes[i];
        projection(p, g);
        for (int repeat = 0; repeat < 3; repeat++) {
            p[0xb0 / 4] = base;  // the game sets it again before rebuilding, but does not reset the cached tan
            rt_persp_update((uintptr_t)p);
            close_to(p[0xb0 / 4], base * g);
            close_to(as_float(rt_persp_aspect((uintptr_t)p)), base * g);
            close_to(p[0xac / 4], g < 1 ? fminf(tan_y / g, max_tan) : tan_y);
            // Vert+ until the cap, then a narrower horizontal view. Wide: the old fixed vertical FOV.
            float want_tan = g < 1 ? fminf(tan_y / g, max_tan) : tan_y;
            close_to(1 / (p[0xac / 4] * p[0xb0 / 4]), 1 / (want_tan * base * g));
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
        x = y = 0; w = 1920 * g; h = 1080;
        widescreen_present_crop(frame, g, crop, &x, &y, &w, &h);
        close_to(x, 0); close_to(y, 0); close_to(w, 1920 * g); close_to(h, 1080);
        close_to(crop[0], 0); close_to(crop[1], 0); close_to(crop[2], 1); close_to(crop[3], 1);
        projection(p, g);
        g_settings.aspect = ASPECT_ORIGINAL;
        rt_persp_update((uintptr_t)p);
        close_to(p[0xb0 / 4], base); close_to(p[0xac / 4], tan_y);
    }
    projection(p, 0.75f);
    p[0xb0 / 4] = 1;
    rt_persp_update((uintptr_t)p);
    close_to(p[0xb0 / 4], 1); close_to(p[0xac / 4], tan_y);
    // Very tall window: bound the scene's vertical FOV at 100 degrees, but never cap the layout camera.
    float cover = 0.4f / base;
    projection(p, cover); rt_persp_update((uintptr_t)p);
    close_to(p[0xac / 4], max_tan);
    close_to(2 * atanf(p[0xac / 4]) * 180 / 3.141592654f, 100);
    projection(p, cover); p[0x9c / 4] = 10000;
    rt_persp_update((uintptr_t)p);
    close_to(p[0xac / 4], tan_y / cover);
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
    float g = 0.75f / base;
    projection(p, g); rt_persp_update((uintptr_t)p);
    touch = true; widescreen_minimap_seen();
    for (int own = 0; own < 2; own++) {
        float m[140] = {0};
        m[0] = 2.0f / 1280; m[5] = 2.0f / 720 * (own ? 1 : g);
        m[19] = 515; m[23] = -245;
        widescreen_ui_rebase(m, g, m[15] > 1.0f);
        close_to(m[5], 2.0f / 720 * g); close_to(m[19], 515); close_to(m[23], -245);
        memset(m, 0, sizeof m);
        m[0] = 2.0f / 1280; m[5] = 2.0f / 720 * (own ? 1 : g); m[15] = 2;
        m[3] = 515.0f / 640 * m[15]; m[7] = -245.0f / 360 * (own ? 1 : g) * m[15];
        widescreen_ui_rebase(m, g, m[15] > 1.0f);
        close_to(m[5], 2.0f / 720 * g); close_to(m[7] / m[15], -245.0f / 360 * g);
    }
    close_to(widescreen_hud_anchor(-574, 320), 0);
    float x, y, radius, w = 1920 * g, h = 1080;
    assert(widescreen_minimap_at(w, h, &x, &y, &radius));
    close_to(x, w * 0.5f + 515 * w / 1280); close_to(y, h * 0.5f - 245 * w / 1280);
    close_to(radius, 105 * w / 1280);
    // A HUD projection cached in any earlier shape follows the current output, including narrow -> wide -> 16:9.
    const float cached[] = {g, 0.75f, 1.0f - 0.0001f, 1, 1.0f + 0.0001f, 1.5f};
    for (unsigned from = 0; from < sizeof cached / sizeof *cached; from++)
        for (unsigned to = 0; to < sizeof cached / sizeof *cached; to++) {
        float old = cached[from], now = cached[to], original[16] = {0}, m[16];
        projection(p, now); rt_persp_update((uintptr_t)p);
        widescreen_set_allowed(true);  // 16:9 itself needs no camera hook, but a camera was reshaped earlier this boot
        g_widened = true;
        original[0] = 2.0f / 1280 / fmaxf(old, 1); original[5] = 2.0f / 720 * fminf(old, 1);
        original[3] = 0.3f / fmaxf(old, 1); original[7] = 0.2f * fminf(old, 1); original[15] = 2;
        memcpy(m, original, sizeof m);
        widescreen_set_factor(old); widescreen_set_factor(now);
        bool changed = widescreen_ui_rebase(m, now, m[15] > 1.0f);
        assert(changed == (from != to));
        close_to(m[0], 2.0f / 1280 / fmaxf(now, 1)); close_to(m[5], 2.0f / 720 * fminf(now, 1));
        close_to(m[3], 0.3f / fmaxf(now, 1)); close_to(m[7], 0.2f * fminf(now, 1));
        if (from == to) assert(!memcmp(m, original, sizeof m));
        assert(!widescreen_ui_rebase(m, now, m[15] > 1.0f));  // no accumulation, even if the renderer sees the snapshot again
        OutScale out;
        output_scale(1920 * now, 1080, true, 2, 1, &out);
        close_to(out.shape, now); close_to(out.scene_sx / out.scene_sy, now);
    }
    puts("widescreen: Vert+, repeated rebuilds and live resize, cached HUD panes/text/touch, wide/16:9 unchanged, title bars, output scale passed");
    return 0;
}
