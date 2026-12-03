/* The audio backend of mc-classic-c for SprintOS: the game mixes 44.1 kHz stereo 16 bit in a callback; a thread asks it for a block, converts it to the 48 kHz the AC'97 card plays and writes it to /dev/sprintaudio
 * (linuxd hands it to audiod). A write that finds audiod's queue full answers EAGAIN: the thread sleeps a moment and tries again, which keeps the pace of the sound. GLSHIM_BEEP=1 makes a short 440 Hz tone at the start
 * (a test of the whole way to the card). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#define IN_RATE 44100
#define OUT_RATE 48000
#define PERIOD 1024
typedef void (*AudioFillCallback)(int16_t *, int);
static int fd = -1;
static pthread_t thread;
static AudioFillCallback fill;
static volatile int running;
static void put_all(const int16_t *pcm, size_t frames) {
    const char *p = (const char *)pcm; size_t left = frames * 4;
    while (left && running) {
        ssize_t n = write(fd, p, left);
        if (n < 0) { if (errno == EAGAIN) { struct timespec t = { 0, 2000000 }; nanosleep(&t, NULL); continue; } return; }
        p += n; left -= (size_t)n;
    }
}
static void *run(void *arg) {
    (void)arg;
    int16_t in[PERIOD * 2], out[(PERIOD * OUT_RATE / IN_RATE + 8) * 2];
    unsigned long acc = 0;
    if (getenv("GLSHIM_BEEP")) {                                   /* half a second of 440 Hz, at 48 kHz */
        static int16_t tone[4800 * 2];
        for (int i = 0; i < 4800; ++i) tone[2 * i] = tone[2 * i + 1] = (int16_t)(9000.0 * sin(2.0 * M_PI * 440.0 * i / OUT_RATE));
        for (int k = 0; k < 5; ++k) put_all(tone, 4800);
    }
    while (running) {
        fill(in, PERIOD);
        acc += (unsigned long)PERIOD * OUT_RATE;
        size_t n = acc / IN_RATE; acc %= IN_RATE;
        for (size_t i = 0; i < n; ++i) {                           /* linear interpolation between the block's frames */
            double pos = (double)i * PERIOD / n; size_t i0 = (size_t)pos; size_t i1 = i0 + 1 < PERIOD ? i0 + 1 : i0; double fr = pos - (double)i0;
            for (int c = 0; c < 2; ++c) out[2 * i + c] = (int16_t)(in[2 * i0 + c] * (1.0 - fr) + in[2 * i1 + c] * fr);
        }
        put_all(out, n);
    }
    return NULL;
}
int AudioBackend_init(AudioFillCallback f) {
    fill = f;
    fd = open("/dev/sprintaudio", O_WRONLY);
    if (fd < 0) return -1;
    running = 1;
    if (pthread_create(&thread, NULL, run, NULL) != 0) { running = 0; close(fd); fd = -1; return -1; }
    return 0;
}
void AudioBackend_shutdown(void) {
    if (fd < 0) return;
    running = 0; pthread_join(thread, NULL); close(fd); fd = -1;
}
