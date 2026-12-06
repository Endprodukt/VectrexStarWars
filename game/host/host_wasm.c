/* host_wasm.c - the simulator in the browser: the kit's vectrexInterface contract (v_directDraw32
 * & co.) with Emscripten. The same game (src/) runs with it in the browser, on the PC (host_sdl.c)
 * and on the UVMC2. Drawing, input, sound and time go through JS hooks on Module.sw, which the
 * page host/wasm/index.html provides (canvas, keyboard and gamepad, Web Audio, saving).
 *
 * host_plat.c (the SD card as a folder) is shared with the PC build: here the card is /sdcard in
 * the browser's memory file system (MEMFS). The page puts roms/starwars.zip there before the game
 * starts and copies config/ back into the browser's storage whenever the game writes it.
 *
 * Frame model (as the kit's sdk_host.c): the game loops and calls v_WaitRecal once per frame;
 * that presents the frame and sleeps with Asyncify until the next one is due (the refresh the
 * game asked for, 50 or 60 Hz). Nothing in src/ knows about the browser.
 *
 * Build: mingw32-make wasm (Makefile, needs the emsdk). Serve build_wasm/ over HTTP. */
#include <emscripten.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <vectrex/vectrexInterface.h>

uint8_t currentButtonState;
int8_t  currentJoy1X, currentJoy1Y;
int8_t  currentJoy2X, currentJoy2Y;

/* ── JS bridges (Module.sw.*, index.html) ───────────────────────────────── */
EM_JS(void, js_line, (int x0, int y0, int x1, int y1, int b), {
    Module.sw.line(x0, y0, x1, y1, b);
});
EM_JS(void, js_present, (int frame, int strokes, int est), {
    Module.sw.present(frame, strokes, est);
});
EM_JS(int, js_buttons, (void), { return Module.sw.buttons() | 0; });
EM_JS(int, js_joy_x, (void), { return Module.sw.joyX() | 0; });
EM_JS(int, js_joy_y, (void), { return Module.sw.joyY() | 0; });
EM_JS(double, js_now, (void), { return performance.now(); });
EM_JS(int, js_audio_open, (void), { return Module.sw.audioOpen() | 0; });
EM_JS(int, js_audio_space, (void), { return Module.sw.audioSpace() | 0; });
EM_JS(void, js_audio_write, (const int16_t *s, int n), {
    Module.sw.audioWrite(HEAP16.subarray(s >> 1, (s >> 1) + n));
});
/* Milliseconds until the next frame is due at hz: a running target on the JS side that re-syncs
 * when the page fell behind (a hidden tab, a long frame), as in the kit's sdk_host.c. */
EM_JS(int, js_frame_delay, (int hz), {
    var now = performance.now();
    var period = 1000 / (hz > 0 ? hz : 50);
    if (Module._swNextFrame === undefined || Module._swNextFrame < now - 4 * period) Module._swNextFrame = now;
    Module._swNextFrame += period;
    var d = Module._swNextFrame - now;
    return d < 0 ? 0 : (d | 0);
});

/* ── contract ───────────────────────────────────────────────────────────── */
static int s_hz = 50, s_frame, s_strokes, s_jumps;
static uint32_t s_est;
static int32_t s_px, s_py;
static double s_t0;

void vectrexinit(int mode)
{
    (void)mode;
    setenv("SW_SD", "/sdcard", 0);      /* host_plat.c: the card folder, before the settings are read */
}

void v_init(void) { s_t0 = js_now(); }
void v_setRefresh(int hz) { if (hz > 0) s_hz = hz; }
void v_setAnalog(int on) { (void)on; }
void v_beamNewStroke(void) {}
void v_setColour(uint32_t rgb) { (void)rgb; }

/* Rough cost of a stroke in bus cycles, the same estimate as host_sdl.c (about 46 per ramp, the
 * length hardly counts; a jump is another ramp). The renderer's budget asks for it
 * (vx_list_cycles); the exact measurement is build/sw_cost.exe. */
static uint32_t isqrt64(uint64_t v) { uint64_t r = 0, bit = 1ull << 62; while (bit > v) bit >>= 2; while (bit) { if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; } return (uint32_t)r; }

void v_directDraw32(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t br)
{
    if (br == 0) return;
    s_strokes++;
    const int64_t dx = x1 - x0, dy = y1 - y0;
    s_est += 40 + isqrt64((uint64_t)(dx * dx + dy * dy)) * 2 / 1000;
    if (x0 != s_px || y0 != s_py) {
        const int64_t jx = x0 - s_px, jy = y0 - s_py;
        s_jumps++;
        s_est += 46 + isqrt64((uint64_t)(jx * jx + jy * jy)) / 1000;
    }
    s_px = x1; s_py = y1;
    js_line((int)x0, (int)y0, (int)x1, (int)y1, (int)br);
}

uint32_t vx_list_cycles(void) { return s_est; }
uint8_t vx_dbg_phase;

/* Sound: 32 kHz mono, as on the jack of the UVMC2; the page mixes it with Web Audio.
 * host_plat.c calls these (vx_audio_*). */
int  sw_host_audio_open(void) { return js_audio_open(); }
int  sw_host_audio_space(void) { return js_audio_space(); }
void sw_host_audio_write(const int16_t *s, int n) { js_audio_write(s, n); }

void v_WaitRecal(void)
{
    js_present(s_frame, s_strokes, (int)s_est);
    s_strokes = s_jumps = 0;
    s_est = 0;
    s_px = s_py = 0;
    s_frame++;
    emscripten_sleep(js_frame_delay(s_hz));
}

uint8_t v_readButtons(void)
{
    currentButtonState = (uint8_t)js_buttons();
    return currentButtonState;
}

void v_readJoystick1Analog(void)
{
    currentJoy1X = (int8_t)js_joy_x();
    currentJoy1Y = (int8_t)js_joy_y();
}
void v_readJoystick2Analog(void) {}

uint32_t v_millis(void) { return (uint32_t)(js_now() - s_t0); }

/* The kit's PSG and sample calls: this game has its own sound board (src/sw/sound). */
void v_setSoundAY(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_writePSG(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_playSample(int a, int b, int c) { (void)a; (void)b; (void)c; }
void v_stopSample(int v) { (void)v; }
int  v_samplePlaying(int v) { (void)v; return 0; }
void v_playMusic(const unsigned char *m) { (void)m; }
void v_stopMusic(void) {}
