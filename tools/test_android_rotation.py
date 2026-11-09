#!/usr/bin/env python3
"""Host checks of the Android orientation contract, production motion-axis mapping and touch layout helpers.
Usage: python3 tools/test_android_rotation.py [--cc clang] [--cxx clang++]
No game files, phone, SDL or Vulkan required.
"""
import argparse
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--cc', default='clang')
p.add_argument('--cxx', default='clang++')
args = p.parse_args()
out = root / 'build/android-rotation-tests'
out.mkdir(parents=True, exist_ok=True)
android = '{http://schemas.android.com/apk/res/android}'
manifest = ET.parse(root / 'android/botwrecompandroid/app/src/main/AndroidManifest.xml').getroot()
activity = next(a for a in manifest.findall('application/activity') if a.get(android + 'name') == '.BOTWRecompAndroidActivity')
assert activity.get(android + 'screenOrientation') == 'fullUser'
assert activity.get(android + 'resizeableActivity') == 'true'
assert {'orientation', 'screenSize', 'smallestScreenSize', 'screenLayout', 'density'} <= set(activity.get(android + 'configChanges').split('|'))
hint = next(m for m in manifest.findall('application/meta-data') if m.get(android + 'name') == 'SDL_ENV.SDL_ORIENTATIONS')
assert set(hint.get(android + 'value').split()) == {'LandscapeLeft', 'LandscapeRight', 'Portrait', 'PortraitUpsideDown'}
assert not any(f.get(android + 'name') == 'android.hardware.screen.landscape' for f in manifest.findall('uses-feature'))

# Compile the actual switch from motion.c. JNI already asks the activity's display rotation every 250 ms (PR #284).
motion = (root / 'runtime/hle/motion.c').read_text()
body = motion[motion.index('static void to_screen('):motion.index('// (the event thread:', motion.index('static void to_screen('))]
(out / 'motion.c').write_text('''#include <assert.h>
static int rotation;
static int screen_turns(void) { return rotation; }
''' + body + '''
int main(void) {
    const float d[] = {1, 2, 3}, want[4][3] = {{1,2,3}, {-2,1,3}, {-1,-2,3}, {2,-1,3}};
    for (rotation = 0; rotation < 4; rotation++) {
        float s[3]; to_screen(d, s);
        for (int i = 0; i < 3; i++) assert(s[i] == want[rotation][i]);
    }
    return 0;
}
''')
subprocess.run([args.cc, '-Wall', '-Wextra', '-Werror', str(out / 'motion.c'), '-o', str(out / 'motion')], check=True)
subprocess.run([str(out / 'motion')], check=True)

# Extract the same default positions, sizes and hit rectangles that the Android UI uses, not a second layout.
source = (root / 'runtime/ui/touch_controls.mm').read_text()
def function(marker):
    start = source.index(marker)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]
constants = re.search(r'enum \{ K_A,.*?K_N \};', source, re.S).group()
buttons = re.search(r'enum \{ TB_A = 0,.*?TB_DOWN \};', source, re.S).group()
controls = re.search(r'typedef struct \{ float x, y, r;.*?\} Ctl;', source).group()
icons = re.search(r'enum \{ I_MOVE,.*?I_N \};', source, re.S).group()
ic_start = source.index('static const struct { int bit; float x, y, r; } IC')
ic_table = source[ic_start:source.index('\n};', ic_start) + 3]
helpers = '\n'.join(function(marker) for marker in [
    'static void default_pos(', 'static void pos_of(', 'static float size_scale(', 'static float size_of(',
    'static float stick_radius(', 'static int edit_bar(', 'static int layout(', 'static bool in_ctl(',
])
(out / 'touch.cpp').write_text('''#include <cassert>
#include <cstring>
#define __ANDROID__ 1
#include "runtime/settings.h"
#include "runtime/ui/touch_layout.h"
''' + constants + '\n' + buttons + '\n' + icons + '\n' + controls + '''
enum { C_MENU=101, C_DONE=102, C_RESET=103, C_CANCEL=104, C_SMALLER=106, C_BIGGER=107 };
''' + ic_table + '''
Settings g_settings;
static float disp_w, disp_h, edit_pos[K_N][2], edit_size[K_N];
static bool editing;
static int edit_sel = -1;
''' + helpers + '''
int main(void) {
    const float sizes[][2] = {{1920,1080}, {2560,1080}, {1080,1920}, {720,2880}, {360,780}, {800,800}, {1920,400}};
    for (auto &s : sizes) {
        disp_w=s[0]; disp_h=s[1];
        for (int k=0;k<K_N;k++) g_settings.touch_pos[k][0]=g_settings.touch_pos[k][1]=-1;
        Ctl c[32]; int n=layout(c); assert(n==17);
        float u=touch_layout_span(disp_w,disp_h)/100;
        for (int i=0;i<n;i++) {
            assert(c[i].x>=0 && c[i].x<=disp_w && c[i].y>=0 && c[i].y<=disp_h);
            assert(in_ctl(&c[i], c[i].x, c[i].y));
            float rx=c[i].rect?c[i].w/2:c[i].r, ry=c[i].rect?c[i].h/2:c[i].r;
            // Preserve the baseline face buttons' half-unit edge bleed, but no control may move off screen.
            assert(c[i].x-rx>=-0.6f*u && c[i].x+rx<=disp_w+0.6f*u);
            assert(c[i].y-ry>=0 && c[i].y+ry<=disp_h);
        }
        float lx,ly,rx,ry; default_pos(K_STICK,&lx,&ly); default_pos(K_RSTICK,&rx,&ry);
        assert(rx-lx > 2*stick_radius());
        for (int k=0;k<I_N;k++) {
            float r=(k==I_MOVE?0.13f:IC[k].r)*touch_layout_span(disp_w,disp_h);
            float x=IC[k].x*disp_w, y=IC[k].y*disp_h;
            assert(x-r>=0 && x+r<=disp_w && y-r>=0 && y+r<=disp_h);
        }
        editing=true; edit_sel=K_A; n=edit_bar(c);
        for (int i=0;i<n;i++) assert(c[i].x-c[i].w/2>=0 && c[i].x+c[i].w/2<=disp_w);
        editing=false;
    }
    return 0;
}
''')
subprocess.run([args.cxx, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', str(root), str(out / 'touch.cpp'), '-o', str(out / 'touch')], check=True)
subprocess.run([str(out / 'touch')], check=True)
print('Android rotation: manifest, all four motion-axis mappings, classic/icon control bounds, hit areas, sticks and editor at 7 generic container sizes passed')
