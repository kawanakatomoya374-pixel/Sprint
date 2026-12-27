/* The Android app: a NativeActivity that plays, with `sprint love`, the LÖVE game it carries (assets/game.love) or the
 * one OpenActivity.java was given.
 * What the game and the interpreter print goes to the log (adb logcat -s sprint) and to files/log.txt. */
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern struct android_app *sp_android_app;
int sprint_main(int argc, char **argv);

static int log_read = -1;
static char log_path[1024];

static void *log_lines(void *arg) {
    (void)arg;
    FILE *in = fdopen(log_read, "r"), *keep = fopen(log_path, "w");
    char line[2048];
    while (in && fgets(line, sizeof line, in)) {
        (void)__android_log_write(ANDROID_LOG_INFO, "sprint", line);
        if (keep) { (void)fputs(line, keep); (void)fflush(keep); }
    }
    return NULL;
}

static void redirect_output(const char *dir) {
    int fd[2];
    pthread_t t;
    (void)snprintf(log_path, sizeof log_path, "%s/log.txt", dir);
    if (pipe(fd) != 0) return;
    log_read = fd[0];
    (void)dup2(fd[1], 1);
    (void)dup2(fd[1], 2);
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    (void)setvbuf(stderr, NULL, _IONBF, 0);
    if (pthread_create(&t, NULL, log_lines, NULL) == 0) (void)pthread_detach(t);
}

/* the game as a file the interpreter can open */
static int unpack(struct android_app *app, const char *path) {
    AAsset *a = AAssetManager_open(app->activity->assetManager, "game.love", AASSET_MODE_STREAMING);
    if (!a) return 0;
    FILE *out = fopen(path, "wb");
    char buf[65536];
    int n = -1, ok = out != NULL;
    while (ok && (n = AAsset_read(a, buf, sizeof buf)) > 0) ok = fwrite(buf, 1, (size_t)n, out) == (size_t)n;
    if (out && fclose(out) != 0) ok = 0;
    AAsset_close(a);
    return ok && n == 0;
}

/* a game that OpenActivity left in next/ is moved to opened/ and played, once: from the icon, the game in the APK plays */
static int take_opened(const char *dir, char *game, size_t cap) {
    char next[1024], from[1400];
    (void)snprintf(next, sizeof next, "%s/next", dir);
    DIR *d = opendir(next);
    if (!d) return 0;
    int found = 0;
    for (struct dirent *e; !found && (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        (void)snprintf(from, sizeof from, "%s/%s", next, e->d_name);
        (void)snprintf(game, cap, "%s/opened", dir);
        (void)mkdir(game, 0700);
        (void)snprintf(game, cap, "%s/opened/%s", dir, e->d_name);
        found = rename(from, game) == 0;
    }
    (void)closedir(d);
    return found;
}

static void play(struct android_app *app) {
    const char *dir = app->activity->internalDataPath;
    static char game[1024], name[] = "sprint", love[] = "love";
    redirect_output(dir);
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
    (void)setenv("HOME", dir, 1);
    (void)chdir(dir);
    int rc = 1, have = take_opened(dir, game, sizeof game);
    if (!have) {
        (void)snprintf(game, sizeof game, "%s/game.love", dir);
        have = unpack(app, game);
    }
    if (have) {
        char *argv[] = {name, love, game, NULL};
        rc = sprint_main(3, argv);
    } else (void)fprintf(stderr, "cannot unpack assets/game.love\n");
    (void)fprintf(stderr, "exit %d\n", rc);
    /* the process ends with the game: the next start begins from nothing */
    ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) {
        int events = 0;
        struct android_poll_source *src = NULL;
        if (ALooper_pollOnce(-1, NULL, &events, (void **)&src) >= 0 && src) src->process(app, src);
    }
    (void)fflush(NULL);
    _exit(0);
}

/* The interpreter counts on a main thread's stack (8 MB); the thread the glue starts has about 1 MB. So the game runs on a
 * thread of its own, which takes over the glue's event loop: the commands' pipe moves to its looper, and the input queue
 * follows when the glue handles APP_CMD_INPUT_CHANGED. */
static void *game_thread(void *arg) {
    struct android_app *app = arg;
    app->looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    (void)ALooper_addFd(app->looper, app->msgread, LOOPER_ID_MAIN, ALOOPER_EVENT_INPUT, NULL, &app->cmdPollSource);
    play(app);
    return NULL;
}

void android_main(struct android_app *app) {
    pthread_attr_t attr;
    pthread_t t;
    sp_android_app = app;
    (void)ALooper_removeFd(app->looper, app->msgread);
    (void)pthread_attr_init(&attr);
    (void)pthread_attr_setstacksize(&attr, (size_t)16U << 20U);
    if (pthread_create(&t, &attr, game_thread, app) == 0) (void)pthread_join(t, NULL);   /* play() ends the process */
}
