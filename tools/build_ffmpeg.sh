#!/bin/sh
# Builds FFmpeg (libavformat, libavcodec, libswscale, libswresample, libavutil) static against musl, position independent, no threads, for the `media` module of the
# SprintOS user processes (os/user/umedia.c, linked by os/os.mk when the libraries are there).
#   sh tools/build_ffmpeg.sh [DIR]      DIR defaults to ../ff (the source goes to DIR/ffmpeg-7.1, os/os.mk looks there; override with FFDIR=...)
# FFmpeg is LGPL 2.1+ (this build enables nothing GPL or non-free); the source is fetched from ffmpeg.org.
set -e
dir=${1:-$(dirname "$0")/../../ff}
mkdir -p "$dir"; cd "$dir"
[ -f ffmpeg.tar.xz ] || curl -sSL -o ffmpeg.tar.xz https://ffmpeg.org/releases/ffmpeg-7.1.tar.xz
[ -d ffmpeg-7.1 ] || tar xf ffmpeg.tar.xz
cd ffmpeg-7.1
./configure --cc=musl-gcc --arch=x86_64 --target-os=linux --enable-static --disable-shared --disable-programs --disable-doc --disable-network --disable-autodetect \
  --disable-pthreads --disable-everything --enable-avcodec --enable-avformat --enable-avutil --enable-swscale --enable-swresample --disable-avdevice --disable-avfilter \
  --enable-protocol=file \
  --enable-demuxer=mov,matroska,avi,mpegts,mpegps,ogg,flv,mp3,wav,gif,flac,aac,asf,m4v,h264,hevc,mpegvideo,ivf,image2,apng,mjpeg,image_webp_pipe,image_jpeg_pipe,image_bmp_pipe,image_tiff_pipe,image_gif_pipe,aiff,ac3,eac3 \
  --enable-decoder=h264,hevc,vp8,vp9,mpeg4,mpeg1video,mpeg2video,mjpeg,theora,msmpeg4v1,msmpeg4v2,msmpeg4v3,h263,flv,wmv1,wmv2,wmv3,vc1,rawvideo,gif,webp,aac,mp3,mp3float,mp2,mp2float,vorbis,opus,flac,pcm_s16le,pcm_s24le,pcm_u8,pcm_s16be,pcm_f32le,ac3,eac3,wmav1,wmav2,alac \
  --enable-parser=h264,hevc,vp8,vp9,mpeg4video,mpegvideo,mpegaudio,aac,vorbis,opus,flac,ac3,h263,mjpeg,png,webp,gif \
  --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,vp9_superframe --enable-small --disable-debug --extra-cflags="-O2 -fPIE"
make -j"$(nproc)"
