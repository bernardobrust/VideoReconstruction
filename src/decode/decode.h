#pragma once

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

#include "dyn_arr.h"
#include "macros.h"
#include "platform.h"
#include "renderer.h"
#include "renderer_pool.h"

typedef struct
{
  s32 video_stream;
  byte *video_file;
  AVFormatContext *fmt;
  AVStream *stream;
  const AVCodec *decoder;
  AVCodecContext *codec;
  AVFrame *frame;
  AVPacket *packet;
  struct SwsContext *sws;
  DynArr *frame_timestamps;
  PlatformMutex frame_timestamps_mutex;
  PlatformMutex *timestamp_mutex;
  bool owns_frame_timestamps;
} VideoPlex;

VideoPlex *init_video (Arena *arena, byte *video_file, s32 decoder_threads);
void shutdown_video (VideoPlex *video_plex);
void video_share_frame_timestamps (VideoPlex *video_plex,
                                   VideoPlex *timestamp_source);

s32 decode_next_frame (VideoPlex *video_plex, RendererPlex *renderer);
s32 decode_seek_to_frame (VideoPlex *video_plex, s64 frame_number,
                          bool *from_start);
s64 video_frame_number_from_timestamp (VideoPlex *video_plex, s64 timestamp);
s64 video_frame_timestamp (VideoPlex *video_plex, s64 frame_number);
void video_record_frame_timestamp (VideoPlex *video_plex, s64 frame_number);
