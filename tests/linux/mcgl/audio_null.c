/* no sound yet (the audio backend of mc-classic-c failing to start just disables it) */
#include <stdint.h>
typedef void (*AudioFillCallback)(int16_t *, int);
int AudioBackend_init(AudioFillCallback fill) { (void)fill; return -1; }
void AudioBackend_shutdown(void) {}
