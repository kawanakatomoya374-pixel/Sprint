/* win32_ctl.inc: the same requests as in x11_ctl.inc for a Win32 window: part of lib_win32.c */
#include <shellapi.h>
static DWORD win_style(const W32 *w) {
    if (w->full || w->bare) return WS_POPUP | (w->bare && w->loose && !w->full ? WS_THICKFRAME : 0);
    return WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | (w->loose ? WS_THICKFRAME | WS_MAXIMIZEBOX : 0);
}
static void new_style(W32 *w) {     /* the same picture area in another frame */
    RECT r = {0, 0, w->w, w->h};
    const DWORD st = win_style(w);
    (void)SetWindowLongPtrW(w->hwnd, GWL_STYLE, (LONG_PTR)(st | WS_VISIBLE));
    AdjustWindowRect(&r, st, FALSE);
    (void)SetWindowPos(w->hwnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}
static void centre(const W32 *w, POINT *p) { p->x = w->w / 2; p->y = w->h / 2; (void)ClientToScreen(w->hwnd, p); }
static void hold_pointer(W32 *w) {
    RECT r;
    if ((!w->grab && !w->relative) || GetFocus() != w->hwnd) { (void)ClipCursor(NULL); return; }
    (void)GetClientRect(w->hwnd, &r);
    (void)MapWindowPoints(w->hwnd, NULL, (POINT *)(void *)&r, 2);
    (void)ClipCursor(&r);
}
static HICON picture_icon(const Canvas *c, int is_icon, int hx, int hy) {
    BITMAPV5HEADER bi;
    memset(&bi, 0, sizeof bi);
    bi.bV5Size = sizeof bi;
    bi.bV5Width = c->w;
    bi.bV5Height = -c->h;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0xff0000;
    bi.bV5GreenMask = 0xff00;
    bi.bV5BlueMask = 0xff;
    bi.bV5AlphaMask = 0xff000000;
    void *bits = NULL;
    HDC dc = GetDC(NULL);
    HBITMAP colour = CreateDIBSection(dc, (BITMAPINFO *)(void *)&bi, DIB_RGB_COLORS, &bits, NULL, 0), mask = CreateBitmap(c->w, c->h, 1, 1, NULL);
    (void)ReleaseDC(NULL, dc);
    HICON r = NULL;
    if (colour && mask && bits) {
        memcpy(bits, c->px, (size_t)c->w * (size_t)c->h * 4);
        ICONINFO in = {is_icon, (DWORD)hx, (DWORD)hy, mask, colour};
        r = CreateIconIndirect(&in);
    }
    if (colour) (void)DeleteObject(colour);
    if (mask) (void)DeleteObject(mask);
    return r;
}
static void dropped_files(W32 *w, HDROP d) {
    const UINT n = DragQueryFileW(d, 0xffffffff, NULL, 0);
    for (UINT i = 0; i < n; i++) {
        const UINT len = DragQueryFileW(d, i, NULL, 0);
        wchar_t *p = malloc(((size_t)len + 1) * sizeof *p);
        wchar_t **more = p ? realloc(w->dropped, (size_t)(w->ndropped + 1) * sizeof *more) : NULL;
        if (!more) { free(p); break; }
        w->dropped = more;
        (void)DragQueryFileW(d, i, p, len + 1);
        w->dropped[w->ndropped] = p;
        WEv e;
        memset(&e, 0, sizeof e);
        e.kind = 14;
        e.x = w->ndropped++;
        push(w, &e);
    }
    DragFinish(d);
}
static char *narrow(const wchar_t *p, int *n) {     /* UTF-8 of it, without the last zero counted */
    *n = WideCharToMultiByte(CP_UTF8, 0, p, -1, NULL, 0, NULL, NULL);
    char *u = *n > 0 ? malloc((size_t)*n) : NULL;
    if (u) (void)WideCharToMultiByte(CP_UTF8, 0, p, -1, u, *n, NULL, NULL);
    if (u) --*n;
    return u;
}
static BOOL CALLBACK count_screen(HMONITOR m, HDC dc, LPRECT r, LPARAM p) {
    (void)dc; (void)r;
    HMONITOR *list = (HMONITOR *)p;
    for (int i = 0; i < 16; i++) if (!list[i]) { list[i] = m; break; }
    return TRUE;
}
static int ctl_int(VM *vm, SpValue v, int *out) {
    if (v.type == T_BOOL || v.type == T_NIL) { *out = sp_truthy(v); return 0; }
    if (v.type != T_INT || v.as.i < -100000 || v.as.i > 100000) return vm_set_error(vm, E_TYPE, "expected an int, not %s", type_name(v));
    *out = (int)v.as.i;
    return 0;
}
static SpValue pair(VM *vm, int a, int b) {
    SArray *r = vm_new_array(vm, 2);
    (void)array_push(vm, r, v_int(a));
    (void)array_push(vm, r, v_int(b));
    return v_obj(T_ARRAY, r);
}
static void screens(VM *vm, SpValue *ret) {
    HMONITOR list[16];
    memset(list, 0, sizeof list);
    (void)EnumDisplayMonitors(NULL, NULL, count_screen, (LPARAM)list);
    SArray *all = vm_new_array(vm, 1);
    *ret = v_obj(T_ARRAY, all);
    for (int i = 0; i < 16 && list[i]; i++) {
        MONITORINFOEXW mi;
        memset(&mi, 0, sizeof mi);
        mi.cbSize = sizeof mi;
        if (!GetMonitorInfoW(list[i], (MONITORINFO *)(void *)&mi)) continue;
        SArray *one = vm_new_array(vm, 6);
        (void)array_push(vm, all, v_obj(T_ARRAY, one));
        int n = 0;
        char *u = narrow(mi.szDevice, &n);
        (void)array_push(vm, one, vstr(vm, u ? u : "", u ? (size_t)n : 0));
        free(u);
        const LONG f[4] = {mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top};
        for (int k = 0; k < 4; k++) (void)array_push(vm, one, v_int(f[k]));
        SArray *modes = vm_new_array(vm, 16);
        (void)array_push(vm, one, v_obj(T_ARRAY, modes));
        DEVMODEW dm;
        memset(&dm, 0, sizeof dm);
        dm.dmSize = sizeof dm;
        DWORD lw = 0, lh = 0;
        for (DWORD k = 0; EnumDisplaySettingsW(mi.szDevice, k, &dm); k++) {
            if (dm.dmPelsWidth == lw && dm.dmPelsHeight == lh) continue;
            lw = dm.dmPelsWidth;
            lh = dm.dmPelsHeight;
            (void)array_push(vm, modes, pair(vm, (int)lw, (int)lh));
        }
    }
}
static int wm_ctl(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    W32 *w = self_win(vm, argv[0], 1);
    if (!w) return 1;
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "ctl needs the name of a request");
    const char *what = AS_STR(argv[1])->dp;
    int v[3] = {0, 0, 0};
    const Canvas *c = argc > 2 ? canvas_peek(argv[2]) : NULL;
    if (!strcmp(what, "dropped")) {
        if (argc < 3 || argv[2].type != T_STRING) return 0;
        for (int i = 0; i < w->ndropped; i++) {
            int n = 0;
            char *u = narrow(w->dropped[i], &n);
            const int same = u && !strcmp(u, AS_STR(argv[2])->dp);
            free(u);
            if (!same) continue;
            FILE *f = _wfopen(w->dropped[i], L"rb");
            if (!f) return 0;
            const int64_t size = _fseeki64(f, 0, SEEK_END) == 0 ? _ftelli64(f) : -1;
            rewind(f);
            if (size >= 0) {
                *ret = typed_u8_new_nz(vm, (size_t)size);
                if (ret->type == T_NATIVE && fread(typed_u8_data(*ret), 1, (size_t)size, f) != (size_t)size) *ret = v_nil();
            }
            (void)fclose(f);
            return 0;
        }
        return 0;
    }
    for (int i = c ? 3 : 2, k = 0; i < argc && k < 3; i++, k++) if (ctl_int(vm, argv[i], &v[k])) return 1;
    if (!strcmp(what, "gl")) {      /* gl(frames wait for the screen): 0 = there is no OpenGL, 1 = it draws, 2 = and frames wait */
        const int ok = gl_open(w);
        *ret = v_int(ok ? 1 + (gl_interval(v[0]) && v[0]) : 0);
    } else if (!strcmp(what, "nogl")) gl_close(w);
    else if (!strcmp(what, "limits")) { w->loose = v[0]; w->least_w = v[1]; w->least_h = v[2]; if (!w->full) new_style(w); }
    else if (!strcmp(what, "border")) { w->bare = !v[0]; if (!w->full) new_style(w); }
    else if (!strcmp(what, "full")) {
        if (v[0] && !w->full) {
            MONITORINFO mi;
            memset(&mi, 0, sizeof mi);
            mi.cbSize = sizeof mi;
            (void)GetWindowRect(w->hwnd, &w->before);
            (void)GetMonitorInfoW(MonitorFromWindow(w->hwnd, MONITOR_DEFAULTTONEAREST), &mi);
            w->full = 1;
            (void)SetWindowLongPtrW(w->hwnd, GWL_STYLE, (LONG_PTR)(WS_POPUP | WS_VISIBLE));
            (void)SetWindowPos(w->hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
        } else if (!v[0] && w->full) {
            w->full = 0;
            (void)SetWindowLongPtrW(w->hwnd, GWL_STYLE, (LONG_PTR)(win_style(w) | WS_VISIBLE));
            (void)SetWindowPos(w->hwnd, NULL, w->before.left, w->before.top, w->before.right - w->before.left, w->before.bottom - w->before.top, SWP_NOZORDER | SWP_FRAMECHANGED);
        }
    } else if (!strcmp(what, "mini")) (void)ShowWindow(w->hwnd, SW_MINIMIZE);
    else if (!strcmp(what, "maxi")) (void)ShowWindow(w->hwnd, SW_MAXIMIZE);
    else if (!strcmp(what, "restore")) (void)ShowWindow(w->hwnd, SW_RESTORE);
    else if (!strcmp(what, "flash")) { FLASHWINFO f = {sizeof f, w->hwnd, FLASHW_ALL | (v[0] ? FLASHW_TIMERNOFG : 0), v[0] ? 0U : 1U, 0}; (void)FlashWindowEx(&f); }
    else if (!strcmp(what, "state")) *ret = v_int((IsIconic(w->hwnd) ? 1 : 0) | (IsZoomed(w->hwnd) ? 2 : 0) | (w->full ? 4 : 0));
    else if (!strcmp(what, "pos")) { POINT p = {0, 0}; (void)ClientToScreen(w->hwnd, &p); *ret = pair(vm, (int)p.x, (int)p.y); }
    else if (!strcmp(what, "move")) {
        RECT r = {v[0], v[1], v[0] + w->w, v[1] + w->h};
        AdjustWindowRect(&r, (DWORD)GetWindowLongPtrW(w->hwnd, GWL_STYLE), FALSE);
        (void)SetWindowPos(w->hwnd, NULL, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else if (!strcmp(what, "fit")) {
        if (v[0] < 1 || v[1] < 1 || v[0] > 16384 || v[1] > 16384) return vm_set_error(vm, E_VALUE, "window size out of range");
        uint32_t *nb = calloc((size_t)v[0] * (size_t)v[1], sizeof *nb);
        if (!nb) return vm_set_error(vm, E_MEMORY, "out of memory");
        free(w->buf);
        w->buf = nb;
        w->w = v[0];
        w->h = v[1];
    } else if (!strcmp(what, "icon")) {
        if (!c) return vm_set_error(vm, E_TYPE, "icon needs a canvas");
        HICON old = w->icon;
        w->icon = picture_icon(c, 1, 0, 0);
        (void)SendMessageW(w->hwnd, WM_SETICON, ICON_SMALL, (LPARAM)w->icon);
        (void)SendMessageW(w->hwnd, WM_SETICON, ICON_BIG, (LPARAM)w->icon);
        if (old) (void)DestroyIcon(old);
    } else if (!strcmp(what, "grab")) { w->grab = v[0]; hold_pointer(w); }
    else if (!strcmp(what, "relative")) {
        POINT p;
        w->relative = v[0];
        hold_pointer(w);
        if (v[0]) { centre(w, &p); (void)SetCursorPos(p.x, p.y); SetCursor(NULL); }
    } else if (!strcmp(what, "warp")) { POINT p = {v[0], v[1]}; (void)ClientToScreen(w->hwnd, &p); (void)SetCursorPos(p.x, p.y); }
    else if (!strcmp(what, "image")) {
        HCURSOR old = w->picture;
        w->picture = c ? (HCURSOR)picture_icon(c, 0, v[0], v[1]) : NULL;
        if (w->picture) SetCursor(w->picture);
        if (old) (void)DestroyCursor(old);
    } else if (!strcmp(what, "screen")) screens(vm, ret);
    else if (!strcmp(what, "key")) {
        char name[16];
        const UINT ext = (v[0] & 256) ? 0xe000U : 0U;
        raw_name(MapVirtualKeyW((UINT)(v[0] & 255) | ext, MAPVK_VSC_TO_VK_EX), (LPARAM)v[0] << 16, name, sizeof name);
        *ret = vstr(vm, name, strlen(name));
    } else if (!strcmp(what, "sleep")) (void)SetThreadExecutionState(ES_CONTINUOUS | (v[0] ? 0U : ES_DISPLAY_REQUIRED));
    else return vm_set_error(vm, E_VALUE, "unknown request '%s'", what);
    return 0;
}
