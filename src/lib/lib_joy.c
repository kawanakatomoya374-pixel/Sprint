/* _joy: game controllers for the love module. Linux: the event devices under /dev/input, numbered as SDL numbers them (so that its GUIDs and
 * mapping strings fit); Windows: XInput; elsewhere there are none.
 *   poll() -> the events since the last call, each an array: [id, "added", name, guid, vendor, product, version, axes, buttons, hats, mapping, can rumble]
 *   [id, "axis", index, -32768 .. 32767] [id, "button", index, 0 or 1] [id, "hat", index, up 1 right 2 down 4 left 8] [id, "removed"]
 *   rumble(id, strong, weak, milliseconds) -> bool */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "../sp.h"
#if defined(__linux__) && !defined(__wasm__)
#define JOY_EV 1
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#elif defined(_WIN32)
#define JOY_X 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int push(VM *vm, SArray *to, const SpValue *v, int n) {
    SArray *e = vm_new_array(vm, n);
    if (!e || array_push(vm, to, v_obj(T_ARRAY, e))) return 1;
    for (int i = 0; i < n; i++) if (array_push(vm, e, v[i])) return 1;
    return 0;
}
static SpValue text(VM *vm, const char *s) { return v_obj(T_STRING, vm_new_string(vm, s, strlen(s))); }
static int event(VM *vm, SArray *to, int id, const char *kind, int index, int value) {
    SArray *e = vm_new_array(vm, 4);
    if (!e || array_push(vm, to, v_obj(T_ARRAY, e)) || array_push(vm, e, v_int(id))) return 1;
    return array_push(vm, e, text(vm, kind)) || array_push(vm, e, v_int(index)) || array_push(vm, e, v_int(value));
}
#if defined(JOY_EV) || defined(JOY_X)
typedef struct { int vendor, product, version, axes, buttons, hats, rumble; const char *name, *guid, *map; } Info;
static int added(VM *vm, SArray *to, int id, const Info *f) {
    SArray *e = vm_new_array(vm, 12);
    if (!e || array_push(vm, to, v_obj(T_ARRAY, e)) || array_push(vm, e, v_int(id))) return 1;
    if (array_push(vm, e, text(vm, "added")) || array_push(vm, e, text(vm, f->name)) || array_push(vm, e, text(vm, f->guid))) return 1;
    const int n[6] = {f->vendor, f->product, f->version, f->axes, f->buttons, f->hats};
    for (int i = 0; i < 6; i++) if (array_push(vm, e, v_int(n[i]))) return 1;
    return array_push(vm, e, text(vm, f->map)) || array_push(vm, e, v_bool(f->rumble));
}
#endif

#ifdef JOY_EV
#define PADS 16
#define HAS(bits, n) ((bits)[(n) / 8] >> ((n) % 8) & 1)
typedef struct {
    int fd, id, effect, rumble;
    char file[24];
    short button[KEY_MAX + 1], axis[ABS_MAX + 1];       /* the number of each, -1: not there */
    int lo[ABS_MAX + 1], hi[ABS_MAX + 1], hat[4];
} Pad;
static Pad *pads[PADS];
static int next_id = 1, quiet_polls;
static time_t seen_sec;
static long seen_ns;
static int put_map(char *m, size_t cap, int at, const char *name, char kind, int index, int mask) {
    char b[48];
    if (index < 0) return at;
    const int k = mask ? snprintf(b, sizeof b, "%.20s:h%d.%d,", name, index, mask) : snprintf(b, sizeof b, "%.20s:%c%d,", name, kind, index);
    if (k <= 0 || (size_t)(at + k) >= cap) return at;
    memcpy(m + at, b, (size_t)k + 1);
    return at + k;
}
/* what the kernel's rules for gamepads say its buttons are */
static void own_map(const Pad *p, const char *guid, const char *name, int vendor, const uint8_t *keys, const uint8_t *abs, char *m, size_t cap) {
    m[0] = 0;
    if (!HAS(keys, BTN_GAMEPAD)) return;
    char clean[128];
    size_t k = 0;
    for (; name[k] && k < sizeof clean - 1; k++) clean[k] = name[k] == ',' ? ' ' : name[k];
    clean[k] = 0;
    int n = snprintf(m, cap, "%s,%s,", guid, clean);
    const int swapped = vendor == 0x045e || strstr(name, "Xbox") || strstr(name, "X-Box");      /* xpad calls X north */
    const struct { const char *name; int code; } b[] = {{"a", BTN_SOUTH}, {"b", BTN_EAST}, {"x", swapped ? BTN_NORTH : BTN_WEST}, {"y", swapped ? BTN_WEST : BTN_NORTH}, {"back", BTN_SELECT},
        {"guide", BTN_MODE}, {"start", BTN_START}, {"leftstick", BTN_THUMBL}, {"rightstick", BTN_THUMBR}, {"leftshoulder", BTN_TL}, {"rightshoulder", BTN_TR}};
    for (size_t i = 0; i < sizeof b / sizeof *b; i++) n = put_map(m, cap, n, b[i].name, 'b', p->button[b[i].code], 0);
    if (HAS(keys, BTN_DPAD_UP)) {
        n = put_map(m, cap, n, "dpup", 'b', p->button[BTN_DPAD_UP], 0);
        n = put_map(m, cap, n, "dpdown", 'b', p->button[BTN_DPAD_DOWN], 0);
        n = put_map(m, cap, n, "dpleft", 'b', p->button[BTN_DPAD_LEFT], 0);
        n = put_map(m, cap, n, "dpright", 'b', p->button[BTN_DPAD_RIGHT], 0);
    } else if (p->hat[0] >= 0) {
        n = put_map(m, cap, n, "dpup", 'h', p->hat[0], 1);
        n = put_map(m, cap, n, "dpdown", 'h', p->hat[0], 4);
        n = put_map(m, cap, n, "dpleft", 'h', p->hat[0], 8);
        n = put_map(m, cap, n, "dpright", 'h', p->hat[0], 2);
    }
    n = put_map(m, cap, n, "leftx", 'a', p->axis[ABS_X], 0);
    n = put_map(m, cap, n, "lefty", 'a', p->axis[ABS_Y], 0);
    n = put_map(m, cap, n, "rightx", 'a', p->axis[ABS_RX], 0);
    n = put_map(m, cap, n, "righty", 'a', p->axis[ABS_RY], 0);
    if (HAS(abs, ABS_Z)) n = put_map(m, cap, n, "lefttrigger", 'a', p->axis[ABS_Z], 0);
    else n = put_map(m, cap, n, "lefttrigger", 'b', p->button[BTN_TL2], 0);
    if (HAS(abs, ABS_RZ)) (void)put_map(m, cap, n, "righttrigger", 'a', p->axis[ABS_RZ], 0);
    else (void)put_map(m, cap, n, "righttrigger", 'b', p->button[BTN_TR2], 0);
}
static int scaled(const Pad *p, int code, int v) {
    const double span = (double)p->hi[code] - p->lo[code];
    if (span <= 0) return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
    const double x = floor(((double)v - p->lo[code]) * 65535.0 / span + 0.5) - 32768.0;
    return x < -32768 ? -32768 : x > 32767 ? 32767 : (int)x;
}
static int hat_now(Pad *p, int h) {
    struct input_absinfo x, y;
    if (ioctl(p->fd, EVIOCGABS((unsigned)(ABS_HAT0X + h * 2)), &x) < 0 || ioctl(p->fd, EVIOCGABS((unsigned)(ABS_HAT0Y + h * 2)), &y) < 0) return 0;
    return (y.value < 0 ? 1 : 0) | (x.value > 0 ? 2 : 0) | (y.value > 0 ? 4 : 0) | (x.value < 0 ? 8 : 0);
}
/* everything as it is now: at the beginning, and after events were lost */
static int state(VM *vm, SArray *to, Pad *p, int all) {
    uint8_t down[KEY_MAX / 8 + 1] = {0};
    (void)ioctl(p->fd, EVIOCGKEY(sizeof down), down);
    for (int i = 0; i <= KEY_MAX; i++) if (p->button[i] >= 0 && (all || HAS(down, i)) && event(vm, to, p->id, "button", p->button[i], HAS(down, i))) return 1;
    for (int i = 0; i <= ABS_MAX; i++) {
        struct input_absinfo a;
        if (p->axis[i] >= 0 && ioctl(p->fd, EVIOCGABS((unsigned)i), &a) >= 0 && event(vm, to, p->id, "axis", p->axis[i], scaled(p, i, a.value))) return 1;
    }
    for (int h = 0; h < 4; h++) if (p->hat[h] >= 0 && event(vm, to, p->id, "hat", p->hat[h], hat_now(p, h))) return 1;
    return 0;
}
static int try_open(VM *vm, SArray *to, const char *file) {
    int slot = -1;
    for (int i = PADS - 1; i >= 0; i--) {
        if (!pads[i]) slot = i;
        else if (strcmp(pads[i]->file, file) == 0) return 0;
    }
    if (slot < 0) return 0;
    char path[48];
    snprintf(path, sizeof path, "/dev/input/%s", file);
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    const int writable = fd >= 0;
    if (fd < 0) fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return 0;
    uint8_t keys[KEY_MAX / 8 + 1] = {0}, abs[ABS_MAX / 8 + 1] = {0}, ff[FF_MAX / 8 + 1] = {0};
    struct input_id id = {0};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0 || ioctl(fd, EVIOCGID, &id) < 0 ||
        !(HAS(keys, BTN_JOYSTICK) || HAS(keys, BTN_GAMEPAD) || HAS(keys, BTN_1) || HAS(keys, BTN_TRIGGER_HAPPY1)) || !HAS(abs, ABS_X) || HAS(keys, BTN_TOUCH) || HAS(keys, BTN_TOOL_PEN)) { close(fd); return 0; }
    Pad *p = calloc(1, sizeof *p);
    if (!p) { close(fd); return 0; }
    p->fd = fd;
    p->id = next_id++;
    p->effect = -1;
    snprintf(p->file, sizeof p->file, "%.20s", file);
    if (writable && ioctl(fd, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && HAS(ff, FF_RUMBLE)) p->rumble = 1;
    int nb = 0, na = 0, nh = 0;
    for (int i = 0; i <= KEY_MAX; i++) p->button[i] = -1;
    for (int i = BTN_JOYSTICK; i <= KEY_MAX; i++) if (HAS(keys, i)) p->button[i] = (short)nb++;
    for (int i = 0; i < BTN_JOYSTICK; i++) if (HAS(keys, i)) p->button[i] = (short)nb++;
    for (int i = 0; i <= ABS_MAX; i++) {
        p->axis[i] = -1;
        struct input_absinfo a;
        if ((i >= ABS_HAT0X && i <= ABS_HAT3Y) || !HAS(abs, i) || ioctl(fd, EVIOCGABS((unsigned)i), &a) < 0) continue;
        p->axis[i] = (short)na++;
        p->lo[i] = a.minimum;
        p->hi[i] = a.maximum;
    }
    for (int h = 0; h < 4; h++) p->hat[h] = HAS(abs, ABS_HAT0X + h * 2) && HAS(abs, ABS_HAT0Y + h * 2) ? nh++ : -1;
    char name[128] = "", guid[33], map[1024];
    if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0 || !name[0]) snprintf(name, sizeof name, "Controller");
    const unsigned bus = id.bustype, ven = id.vendor, pro = id.product, ver = id.version;
    if (id.vendor && id.product)
        snprintf(guid, sizeof guid, "%02x%02x0000%02x%02x0000%02x%02x0000%02x%02x0000", bus & 255, bus >> 8, ven & 255, ven >> 8, pro & 255, pro >> 8, ver & 255, ver >> 8);
    else {
        int k = snprintf(guid, sizeof guid, "%02x%02x0000", bus & 255, bus >> 8), end = 0;
        for (int i = 0; i < 12; i++) { if (!end && i < 11 && name[i]) k += snprintf(guid + k, sizeof guid - (size_t)k, "%02x", (unsigned char)name[i]); else { end = 1; k += snprintf(guid + k, sizeof guid - (size_t)k, "00"); } }
    }
    own_map(p, guid, name, id.vendor, keys, abs, map, sizeof map);
    pads[slot] = p;
    const Info f = {id.vendor, id.product, id.version, na, nb, nh, p->rumble, name, guid, map};
    return added(vm, to, p->id, &f) || state(vm, to, p, 0);
}
static int j_poll(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    (void)argv;
    SArray *out = vm_new_array(vm, 0);
    if (!out) return 1;
    *ret = v_obj(T_ARRAY, out);
    if (!(vm->caps & CAP_WINDOW)) return 0;
    struct stat st;
    if (quiet_polls-- <= 0 && stat("/dev/input", &st) == 0) {
        quiet_polls = 60;
        /* new nodes get their permissions a moment after they appear: a changed directory is looked through for a while */
        if (st.st_mtim.tv_sec != seen_sec || st.st_mtim.tv_nsec != seen_ns || time(NULL) - st.st_mtim.tv_sec < 5) {
            seen_sec = st.st_mtim.tv_sec;
            seen_ns = st.st_mtim.tv_nsec;
            DIR *d = opendir("/dev/input");
            const struct dirent *e;
            int bad = 0;
            while (d && !bad && (e = readdir(d)) != NULL) if (strncmp(e->d_name, "event", 5) == 0 && strlen(e->d_name) < 20) bad = try_open(vm, out, e->d_name);
            if (d) (void)closedir(d);
            if (bad) return 1;
        }
    }
    for (int i = 0; i < PADS; i++) {
        Pad *p = pads[i];
        if (!p) continue;
        struct input_event ev[32];
        ssize_t n;
        int hats = 0;
        while ((n = read(p->fd, ev, sizeof ev)) > 0) {
            for (size_t k = 0; k < (size_t)n / sizeof *ev; k++) {
                const int c = ev[k].code, v = ev[k].value;
                if (ev[k].type == EV_KEY && c <= KEY_MAX && p->button[c] >= 0 && v != 2) { if (event(vm, out, p->id, "button", p->button[c], v)) return 1; }
                else if (ev[k].type == EV_ABS && c >= ABS_HAT0X && c <= ABS_HAT3Y) hats |= 1 << (c - ABS_HAT0X) / 2;
                else if (ev[k].type == EV_ABS && c <= ABS_MAX && p->axis[c] >= 0) { if (event(vm, out, p->id, "axis", p->axis[c], scaled(p, c, v))) return 1; }
                else if (ev[k].type == EV_SYN && c == SYN_DROPPED && state(vm, out, p, 1)) return 1;
            }
        }
        for (int h = 0; h < 4; h++) if (hats >> h & 1 && p->hat[h] >= 0 && event(vm, out, p->id, "hat", p->hat[h], hat_now(p, h))) return 1;
        if (n < 0 && errno != EAGAIN && errno != EINTR) {
            (void)close(p->fd);
            const SpValue v[2] = {v_int(p->id), text(vm, "removed")};
            free(p);
            pads[i] = NULL;
            if (push(vm, out, v, 2)) return 1;
        }
    }
    return 0;
}
static int j_rumble(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm;
    (void)argc;
    *ret = v_bool(0);
    for (int i = 0; i < 4; i++) if (argv[i].type != T_INT) return vm_set_error(vm, E_TYPE, "rumble() takes four integers");
    for (int i = 0; i < PADS; i++) {
        Pad *p = pads[i];
        if (!p || p->id != argv[0].as.i || !p->rumble) continue;
        struct ff_effect e;
        memset(&e, 0, sizeof e);
        e.type = FF_RUMBLE;
        e.id = (__s16)p->effect;
        e.u.rumble.strong_magnitude = (__u16)argv[1].as.i;
        e.u.rumble.weak_magnitude = (__u16)argv[2].as.i;
        e.replay.length = (__u16)(argv[3].as.i < 0 || argv[3].as.i > 32767 ? 32767 : argv[3].as.i);
        if (ioctl(p->fd, EVIOCSFF, &e) < 0) return 0;
        p->effect = e.id;
        struct input_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = EV_FF;
        ev.code = (__u16)e.id;
        ev.value = argv[1].as.i || argv[2].as.i;
        *ret = v_bool(write(p->fd, &ev, sizeof ev) == (ssize_t)sizeof ev);
    }
    return 0;
}

#elif defined(JOY_X)
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } XState;
typedef struct { WORD strong, weak; } XRumble;
typedef DWORD(WINAPI *XGet)(DWORD, XState *);
typedef DWORD(WINAPI *XSet)(DWORD, XRumble *);
static XGet xget;
static XSet xset;
static struct { int id; XState s; } pads[4];
static int next_id = 1, looked, turn;
static const WORD xbutton[11] = {0x1000, 0x2000, 0x4000, 0x8000, 0x0100, 0x0200, 0x0020, 0x0010, 0x0040, 0x0080, 0x0400};
static int j_poll(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    (void)argv;
    SArray *out = vm_new_array(vm, 0);
    if (!out) return 1;
    *ret = v_obj(T_ARRAY, out);
    if (!(vm->caps & CAP_WINDOW)) return 0;
    if (!looked) {
        looked = 1;
        HMODULE lib = LoadLibraryA("xinput1_4.dll");
        if (!lib) lib = LoadLibraryA("xinput1_3.dll");
        if (!lib) lib = LoadLibraryA("xinput9_1_0.dll");
        if (lib) {
            FARPROC a = GetProcAddress(lib, "XInputGetState"), b = GetProcAddress(lib, "XInputSetState");
            memcpy(&xget, &a, sizeof xget);
            memcpy(&xset, &b, sizeof xset);
        }
    }
    if (!xget) return 0;
    turn = (turn + 1) & 255;
    for (int i = 0; i < 4; i++) {
        if (!pads[i].id && (turn & 63) != i) continue;      /* asking for one that is not there is slow */
        XState s;
        memset(&s, 0, sizeof s);
        if (xget((DWORD)i, &s) != 0) {
            if (pads[i].id) {
                const SpValue v[2] = {v_int(pads[i].id), text(vm, "removed")};
                pads[i].id = 0;
                if (push(vm, out, v, 2)) return 1;
            }
            continue;
        }
        const int first = !pads[i].id;
        if (first) {
            pads[i].id = next_id++;
            memset(&pads[i].s, 0, sizeof pads[i].s);
            const char *guid = "78696e70757401000000000000000000";
            const Info f = {0x045e, 0x028e, 0, 6, 11, 1, 1, "XInput Controller", guid,
                "78696e70757401000000000000000000,XInput Controller,a:b0,b:b1,back:b6,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b10,leftshoulder:b4,leftstick:b8,lefttrigger:a2,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b9,righttrigger:a5,rightx:a3,righty:a4,start:b7,x:b2,y:b3,"};
            if (added(vm, out, pads[i].id, &f)) return 1;
        }
        const XState o = pads[i].s;
        pads[i].s = s;
        const int now[6] = {s.lx, -1 - s.ly, s.lt * 257 - 32768, s.rx, -1 - s.ry, s.rt * 257 - 32768}, old[6] = {o.lx, -1 - o.ly, o.lt * 257 - 32768, o.rx, -1 - o.ry, o.rt * 257 - 32768};
        for (int k = 0; k < 6; k++) if ((first || now[k] != old[k]) && event(vm, out, pads[i].id, "axis", k, now[k])) return 1;
        for (int k = 0; k < 11; k++) if ((s.buttons ^ o.buttons) & xbutton[k] && event(vm, out, pads[i].id, "button", k, (s.buttons & xbutton[k]) != 0)) return 1;
        if ((s.buttons ^ o.buttons) & 15) {
            const int b = s.buttons;
            if (event(vm, out, pads[i].id, "hat", 0, (b & 1) | (b & 8 ? 2 : 0) | (b & 2 ? 4 : 0) | (b & 4 ? 8 : 0))) return 1;
        }
    }
    return 0;
}
static int j_rumble(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    *ret = v_bool(0);
    for (int i = 0; i < 4; i++) if (argv[i].type != T_INT) return vm_set_error(vm, E_TYPE, "rumble() takes four integers");
    for (int i = 0; i < 4; i++) if (xset && pads[i].id && pads[i].id == argv[0].as.i) {
        XRumble r = {(WORD)argv[1].as.i, (WORD)argv[2].as.i};
        *ret = v_bool(xset((DWORD)i, &r) == 0);
    }
    return 0;
}
#else
static int j_poll(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    (void)argv;
    (void)push;
    (void)event;
    SArray *out = vm_new_array(vm, 0);
    if (!out) return 1;
    *ret = v_obj(T_ARRAY, out);
    return 0;
}
static int j_rumble(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; (void)argv; *ret = v_bool(0); return 0; }
#endif
const NativeDesc lib_joy_fns[] = {{"poll", 0, 0, j_poll}, {"rumble", 4, 4, j_rumble}, {NULL, 0, 0, NULL}};
