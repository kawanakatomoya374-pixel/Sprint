#include "cos.h"
/* GUITEST: a window with a gradient, a red square that follows the mouse, keys echoed on the console. GUITEST_AUTO=1: no waiting for input (exits after 40 frames). */
int main(int argc, char **argv) {
    cos_win_info_t wi;
    int64_t h = cos_win2_create("guitest", 320, 200, &wi);
    if (h <= 0) { cos_printf("GUI_FAIL create\n"); return 1; }
    int auto_mode = cos_getenv("GUITEST_AUTO") != 0;
    int mx = 160, my = 100, clicks = 0, keys = 0, frames = 0, moves = 0;
    for (;;) {
        for (int y = 0; y < wi.height; y++)
            for (int x = 0; x < wi.width; x++)
                wi.pixels[y * wi.stride + x] = ((x * 255 / wi.width) << 16) | ((y * 255 / wi.height) << 8) | 0x40;
        for (int y = my - 10; y < my + 10; y++) for (int x = mx - 10; x < mx + 10; x++)
            if (x >= 0 && y >= 0 && x < wi.width && y < wi.height) wi.pixels[y * wi.stride + x] = 0xFF0000;
        for (int i = 0; i < clicks && i < 30; i++) for (int y = 160; y < 172; y++) for (int x = 6 + i * 10; x < 14 + i * 10; x++) wi.pixels[y * wi.stride + x] = 0x2060FF;   /* blue: clicks */
        for (int i = 0; i < keys && i < 30; i++) for (int y = 178; y < 190; y++) for (int x = 6 + i * 10; x < 14 + i * 10; x++) wi.pixels[y * wi.stride + x] = 0xFFFFFF;   /* white: keys */
        for (int i = 0; i < moves / 20 && i < 30; i++) for (int y = 142; y < 154; y++) for (int x = 6 + i * 10; x < 14 + i * 10; x++) wi.pixels[y * wi.stride + x] = 0x00FFFF;   /* cyan: pointer moves */
        cos_win2_present(h);
        cos_win_event_t ev;
        int got = cos_win2_wait(h, &ev, 50);
        while (got > 0) {
            if (ev.type == COS_EV_MOUSE_MOVE) { mx = ev.x; my = ev.y; moves++; }
            else if (ev.type == COS_EV_MOUSE_DOWN) clicks++;
            else if (ev.type == COS_EV_KEY) { keys++; if (ev.ascii) cos_printf("GUI key '%c'\n", ev.ascii); else cos_printf("GUI special %d\n", ev.special); if (ev.special == COS_KEY_ESC) goto done; }
            else if (ev.type == COS_EV_CLOSE) goto done;
            got = cos_win2_poll(h, &ev);
        }
        if (auto_mode && ++frames >= 40) break;
    }
done:
    cos_printf("GUI_PASS window %dx%d frames=%d clicks=%d keys=%d\n", wi.width, wi.height, frames, clicks, keys);
    cos_win2_close(h);
    return 0;
}
