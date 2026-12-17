#include "cos.h"
static volatile int got_sig;
static void on_sig(int s) { got_sig = s; }
static int fails;
#define CHECK(c, what) do { if (!(c)) { cos_printf("SYS_FAIL %s\n", what); fails++; } } while (0)
int main(int argc, char **argv) {
    if (argc > 1 && !cos_strcmp(argv[1], "child")) { cos_printf("child argc=%d arg2=%s\n", argc, argc > 2 ? argv[2] : "-"); return 7; }
    /* spawn + waitpid with arguments */
    const char *av[] = { argv[0], "child", "xyz", 0 };
    int64_t pid = cos_spawn_argv(argv[0], av, 0);
    CHECK(pid > 0, "spawn");
    int st = -1; int64_t r = cos_waitpid(pid, &st, true);
    CHECK(r == pid && st == 7, "waitpid status 7");
    /* directories */
    cos_mkdir("/systest"); cos_write_file("/systest/a.txt", "hello", 5); cos_mkdir("/systest/sub");
    cos_dirent_ex_t de[8]; int n = cos_listdir_ex("/systest", de, 8);
    CHECK(n == 2, "listdir_ex count");
    int d = cos_opendir("/systest"); int seen = 0, dirs = 0; cos_dirent_t e;
    while (d > 0 && cos_readdir(d, &e) == 1) { seen++; dirs += e.is_dir; }
    CHECK(seen == 2 && dirs == 1, "opendir/readdir"); if (d > 0) cos_close(d);
    cos_stat_ex_t sx; CHECK(cos_stat_ex("/systest/a.txt", &sx) == 0 && sx.size == 5 && !sx.is_dir, "stat_ex");
    uint64_t tot = 0, fr = 0; CHECK(cos_fs_space(&tot, &fr) == 0 && tot > 0, "fs_space");
    cos_unlink("/systest/a.txt"); cos_unlink("/systest/sub"); cos_unlink("/systest");
    /* clipboard, clock */
    cos_clip_set("copied", 6); char cb[16] = {0}; CHECK(cos_clip_get(cb, sizeof cb) == 6 && !cos_strcmp(cb, "copied"), "clipboard");
    cos_datetime_t dt; CHECK(cos_rtc_now(&dt) == 0 && dt.year >= 2024 && dt.month >= 1 && dt.month <= 12, "rtc");
    /* signals to ourselves */
    cos_signal(10, on_sig); cos_kill(cos_getpid(), 10);
    for (int i = 0; i < 50 && !got_sig; i++) cos_sleep_ms(10);
    CHECK(got_sig == 10, "signal handler");
    /* window title and resize */
    cos_win_info_t wi; int64_t h = cos_win2_create("first", 200, 100, &wi);
    CHECK(h > 0, "win create"); cos_win2_set_title(h, "Renamed by systest");
    CHECK(cos_win2_resize(h, 300, 150, &wi) == 0 && wi.width == 300 && wi.height == 150, "win resize");
    for (int i = 0; i < 300 * 150; i++) wi.pixels[i] = 0x3060C0; cos_win2_present(h);
    if (cos_getenv("SYSTEST_HOLD")) cos_sleep_ms(30000);
    cos_win2_close(h);
    if (!fails) cos_printf("SYS_PASS spawn, waitpid, dirs, stat, clipboard, rtc, signals, window title/resize\n");
    return fails;
}
