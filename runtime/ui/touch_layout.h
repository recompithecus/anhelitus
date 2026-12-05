// Use the game's native 16:9 canvas as the reference for control sizes and spacing. Fit it to both container
// axes, so either touch layout remains inside a tall window without changing its saved positions or styling.
#pragma once
#include <math.h>

static inline float touch_layout_span(float w, float h) { return fminf(h, w / (16.0f / 9.0f)); }
