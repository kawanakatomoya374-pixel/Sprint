#ifndef OS_UDEV_H
#define OS_UDEV_H
#include "sprint.h"
int udev_register(SpVM *vm);
int umedia_register(SpVM *vm);   /* umedia.c: the `media` module (FFmpeg), when the image is built with it */
#endif
