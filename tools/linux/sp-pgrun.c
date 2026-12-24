/* sp-pgrun: runs a list of Piglit tests (tools/linux/piglit_pick.py) on SprintOS. Each line "name<TAB>binary<TAB>args" is run from /usr/lib/x86_64-linux-gnu/piglit/bin
   with a time limit; the result is what the test prints ("PIGLIT: {"result": "pass"}") or, if it printed none, how it ended. One line per test on stdout:
   "PGRUN <result> <seconds> <name>"; after a failed test the first lines of its output follow ("PGOUT ..."). At the end: "PGRUN done pass=.. fail=.. skip=.. crash=.. timeout=..". */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <poll.h>
#include <errno.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
    const char *list = argc > 1 ? argv[1] : "/usr/share/sp-test/piglit.list";
    int limit = getenv("PG_TIMEOUT") ? atoi(getenv("PG_TIMEOUT")) : 60;
    const char *filter = getenv("PG_FILTER");
    FILE *f = fopen(list, "r");
    if (!f) { perror("PGRUN list"); return 1; }
    char *line = NULL; size_t cap = 0;
    int n_pass = 0, n_fail = 0, n_skip = 0, n_crash = 0, n_timeout = 0;
    while (getline(&line, &cap, f) > 0) {
        line[strcspn(line, "\n")] = 0;
        char *name = line, *bin = strchr(name, '\t'); if (!bin) continue; *bin++ = 0;
        char *args = strchr(bin, '\t'); if (!args) continue; *args++ = 0;
        if (filter && *filter) {              /* PG_FILTER: names (or parts of names) separated by | */
            int hit = 0; char *fc = strdup(filter);
            for (char *t = strtok(fc, "|"); t; t = strtok(NULL, "|")) if (strstr(name, t)) { hit = 1; break; }
            free(fc);
            if (!hit) continue;
        }
        char cmd[1024]; snprintf(cmd, sizeof cmd, "exec /usr/lib/x86_64-linux-gnu/piglit/bin/%s %s 2>&1", bin, args);
        int pf[2]; if (pipe(pf)) return 1;
        double t0 = now();
        pid_t p = fork();
        if (p == 0) {
            setpgid(0, 0); dup2(pf[1], 1); dup2(pf[1], 2); close(pf[0]); close(pf[1]);
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL); _exit(127);
        }
        close(pf[1]);
        char out[8192]; size_t on = 0; int timed_out = 0;
        for (;;) {
            struct pollfd pfd = { pf[0], POLLIN, 0 };
            double left = limit - (now() - t0);
            if (left <= 0) { timed_out = 1; kill(-p, SIGKILL); break; }
            int r = poll(&pfd, 1, (int)(left * 1000));
            if (r <= 0) continue;
            char b[1024]; ssize_t k = read(pf[0], b, sizeof b);
            if (k <= 0) break;
            if (on + k < sizeof out - 1) { memcpy(out + on, b, k); on += k; }
        }
        out[on] = 0; close(pf[0]);
        int st = 0; waitpid(p, &st, 0);
        const char *res = NULL; char rbuf[32] = "";
        const char *m = strstr(out, "PIGLIT: {\"result\": \"");
        if (m) { m += 20; size_t k = strcspn(m, "\""); if (k < sizeof rbuf) { memcpy(rbuf, m, k); rbuf[k] = 0; res = rbuf; } }
        if (!res && strstr(out, "\"enumerate subtests\"")) res = "skip";      /* a test that only lists its subtests: the runner would run each by name */
        if (timed_out) res = "timeout";
        else if (!res) res = WIFSIGNALED(st) ? "crash" : WEXITSTATUS(st) == 0 ? "pass" : WEXITSTATUS(st) == 77 ? "skip" : "fail";
        if (!strcmp(res, "pass")) n_pass++; else if (!strcmp(res, "skip") || !strcmp(res, "warn")) n_skip++; else if (!strcmp(res, "timeout")) n_timeout++; else if (!strcmp(res, "crash")) n_crash++; else n_fail++;
        printf("PGRUN %s %.1f %s\n", res, now() - t0, name);
        if (!strcmp(res, "skip") && getenv("PG_SKIPWHY")) {      /* why a test skipped (a missing extension, a missing config ...) */
            int shown = 0; for (char *s = strtok(out, "\n"); s && shown < 2; s = strtok(NULL, "\n"), shown++) printf("PGSKIP %s\n", s);
        }
        if (strcmp(res, "pass") && strcmp(res, "skip")) {
            if (WIFSIGNALED(st)) printf("PGOUT (killed by signal %d)\n", WTERMSIG(st)); else printf("PGOUT (exit status %d)\n", WEXITSTATUS(st));
            int shown = 0, maxl = !strcmp(res, "crash") ? 40 : 4; for (char *s = strtok(out, "\n"); s && shown < maxl; s = strtok(NULL, "\n"), shown++) printf("PGOUT %s\n", s);
        }
        fflush(stdout);
    }
    printf("PGRUN done pass=%d fail=%d skip=%d crash=%d timeout=%d\n", n_pass, n_fail, n_skip, n_crash, n_timeout); fflush(stdout);
    return 0;
}
