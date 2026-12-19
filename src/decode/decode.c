#include "decode.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/motion_vector.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>

#include "basic.h"

VideoPlex *
init_video (Arena *arena, byte *video_file, s32 decoder_threads)
{
  assert (arena != NULL && decoder_threads > 0);

#ifndef DNDEBUG
  printf ("Using %d decoder threads\n", decoder_threads);
#endif

  VideoPlex *video_plex
      = arena_alloc (arena, sizeof (*video_plex), _Alignof (VideoPlex));
  assert (video_plex != NULL);

  memset (video_plex, 0, sizeof (*video_plex));
  video_plex->video_file = video_file;
  platform_mutex_init (&video_plex->frame_timestamps_mutex);
  video_plex->timestamp_mutex = &video_plex->frame_timestamps_mutex;
  video_plex->owns_frame_timestamps = true;

  if (avformat_open_input (&video_plex->fmt, video_file, NULL, NULL) < 0)
    {
      fprintf (stderr, "Could not open video file.\n");
      goto fail;
    }

  if (avformat_find_stream_info (video_plex->fmt, NULL) < 0)
    {
      fprintf (stderr,
               "Could not find stream info. Is the file correctly encoded?\n");
      goto fail;
    }

  // Get only the video stream (ignore audio for example)
  video_plex->video_stream = -1;
  for (u32 i = 0; i < video_plex->fmt->nb_streams; ++i)
    {
      if (video_plex->fmt->streams[i]->codecpar->codec_type
          == AVMEDIA_TYPE_VIDEO)
        {
          video_plex->video_stream = i;
          break;
        }
    }

  if (video_plex->video_stream < 0)
    {
      fprintf (stderr,
               "No video stream found. Is the file correctly encoded?\n");
      goto fail;
    }

  video_plex->stream = video_plex->fmt->streams[video_plex->video_stream];
  // Requesting the modified libdav1d codec
  video_plex->decoder = avcodec_find_decoder_by_name ("libdav1d");
  // Impossible if compiled using nob
  if (!video_plex->decoder)
    {
      fprintf (stderr,
               "Modified libdavid not found, did you install the FFmpeg"
               " libraries corectly?\n");
      goto fail;
    }

  video_plex->codec = avcodec_alloc_context3 (video_plex->decoder);
  assert (video_plex->codec != NULL);

  if (avcodec_parameters_to_context (video_plex->codec,
                                     video_plex->stream->codecpar)
      < 0)
    {
      fprintf (stderr, "Could not copy codec parameters\n");
      goto fail;
    }

  // The libdav1d wrapper maps thread_count to dav1d's thread count. Keep it at
  // least one because zero selects automatic core detection
  video_plex->codec->thread_count = decoder_threads;

  video_plex->codec->export_side_data |= AV_CODEC_EXPORT_DATA_AV1_COMPRESSION;

  // Important: we need to set the export_mvs flag to get motion vectors
  av_opt_set_int (video_plex->codec, "flags2", AV_CODEC_FLAG2_EXPORT_MVS, 0);
  if (avcodec_open2 (video_plex->codec, video_plex->decoder, NULL) < 0)
    {
      fprintf (stderr, "Could not open decoder\n");
      goto fail;
    }

#ifndef NDEBUG
  printf ("Resolution: %dx%d\n", video_plex->codec->width,
          video_plex->codec->height);
#endif

  video_plex->frame = av_frame_alloc ();
  assert (video_plex->frame != NULL);

  video_plex->packet = av_packet_alloc ();
  assert (video_plex->packet != NULL);

  // Used for going back, we need the timestamps for seek
  video_plex->frame_timestamps = dyn_arr_init (256, sizeof (s64));

  return video_plex;

fail:
  return NULL;
}

void
shutdown_video (VideoPlex *video_plex)
{
  assert (video_plex != NULL);

  if (video_plex->sws != NULL)
    sws_freeContext (video_plex->sws);

  av_packet_free (&video_plex->packet);
  av_frame_free (&video_plex->frame);
  avcodec_free_context (&video_plex->codec);
  avformat_close_input (&video_plex->fmt);
  if (video_plex->owns_frame_timestamps)
    {
      dyn_arr_free (video_plex->frame_timestamps);
      platform_mutex_destroy (&video_plex->frame_timestamps_mutex);
    }
}

void
video_share_frame_timestamps (VideoPlex *video_plex,
                              VideoPlex *timestamp_source)
{
  assert (video_plex != NULL && timestamp_source != NULL
          && video_plex != timestamp_source
          && video_plex->owns_frame_timestamps
          && timestamp_source->timestamp_mutex != NULL);

  dyn_arr_free (video_plex->frame_timestamps);
  platform_mutex_destroy (&video_plex->frame_timestamps_mutex);
  video_plex->frame_timestamps = timestamp_source->frame_timestamps;
  video_plex->timestamp_mutex = timestamp_source->timestamp_mutex;
  video_plex->owns_frame_timestamps = false;
}

// We may want to factor the scaling out of here
// Convention:
// negative = error
// 0 = ok
// 1 = end
s32
decode_next_frame (VideoPlex *video_plex, RendererPlex *renderer)
{
  assert (video_plex != NULL && renderer != NULL);

  bool got_frame = false;

  while (!got_frame)
    {
      s32 ret = av_read_frame (video_plex->fmt, video_plex->packet);

      if (ret < 0)
        {
          // Input is exhausted, flush the decoder
          ret = avcodec_send_packet (video_plex->codec, NULL);

          if (ret < 0 && ret != AVERROR_EOF)
            {
              fprintf (stderr, "Error flushing decoder.\n");
              return -1;
            }

          // Receive any frames buffered inside the decoder
          while (!got_frame)
            {
              ret = avcodec_receive_frame (video_plex->codec,
                                           video_plex->frame);

              // OK
              if (ret == 0)
                {
                  got_frame = true;
                  break;
                }

              // No more frames. This really is the end
              if (ret == AVERROR_EOF)
                return 1;

              // Shouldn't normally happen after flushing, but isn't an error
              if (ret == AVERROR (EAGAIN))
                return 1;

              fprintf (stderr, "Error receiving flushed frame.\n");
              return -1;
            }

          break;
        }

      // Ignore non-video packets
      if (video_plex->packet->stream_index != video_plex->video_stream)
        {
          av_packet_unref (video_plex->packet);
          continue;
        }

      // Let the decoder do it's thing
      ret = avcodec_send_packet (video_plex->codec, video_plex->packet);
      av_packet_unref (video_plex->packet);

      if (ret < 0)
        {
          fprintf (stderr, "Error sending packet to decoder.\n");
          return -1;
        }

      // A packet can produce zero, one, or multiple frames
      while (!got_frame)
        {
          // Get the decoded frame
          ret = avcodec_receive_frame (video_plex->codec, video_plex->frame);

          // OK
          if (ret == 0)
            {
              got_frame = true;
              break;
            }

          if (ret == AVERROR (EAGAIN))
            break;

          if (ret == AVERROR_EOF)
            return 1;

          fprintf (stderr, "Error receiving decoded frame.\n");
          return -1;
        }
    }

  // Convert the decoded frame. We may want to factor this out
  s32 width = video_plex->codec->width, height = video_plex->codec->height,
      pixel_format = video_plex->frame->format;

  // Using RGBA was swapping the colors, so we use BGRA instead (has to do with
  // endiannes, swizzle operations may help?)
  video_plex->sws = sws_getCachedContext (
      video_plex->sws, width, height, pixel_format, width, height,
      AV_PIX_FMT_BGRA, SWS_BILINEAR, NULL, NULL, NULL);
  assert (video_plex->sws != NULL);

  // 0 => Y (luminance)
  // 1 => U (chroma)
  // 2 => V (chroma)
  // 3 => Alpha
  u8 *dst_data[4] = { (u8 *)renderer->image_buffer, NULL, NULL, NULL };
  // In preactice this is the stride, we have 4 bytes (RGBA) per slot in the
  // array
  s32 dst_linesize[4] = { width * 4, 0, 0, 0 };

  // Converting the image to the format used by the platform layer image buffer
  sws_scale (video_plex->sws, (const u8 *const *)video_plex->frame->data,
             video_plex->frame->linesize, 0, height, dst_data, dst_linesize);

  return 0;
}

s32
decode_seek_to_frame (VideoPlex *video_plex, s64 frame_number,
                      bool *from_start)
{
  assert (video_plex != NULL && frame_number >= 0 && from_start != NULL);

  s32 result;
  s64 timestamp;

  // Seek by the recorded presentation timestamp when it is available
  timestamp = video_frame_timestamp (video_plex, frame_number);
  if (timestamp == AV_NOPTS_VALUE)
    {
      timestamp = video_plex->stream->start_time;
      if (timestamp == AV_NOPTS_VALUE)
        timestamp = 0;
      result = av_seek_frame (video_plex->fmt, video_plex->video_stream,
                              timestamp, AVSEEK_FLAG_BACKWARD);
      *from_start = true;
    }
  else
    {
      result = av_seek_frame (video_plex->fmt, video_plex->video_stream,
                              timestamp, AVSEEK_FLAG_BACKWARD);
      *from_start = false;
    }
  if (result < 0)
    {
      fprintf (stderr, "Could not seek to frame %lld.\n",
               (long long)frame_number);
      return -1;
    }

  // FFmpeg seeks to an earlier independent frame, discard references from the
  // previous decoder position before decoding forward from there
  avcodec_flush_buffers (video_plex->codec);
  return 0;
}

s64
video_frame_number_from_timestamp (VideoPlex *video_plex, s64 timestamp)
{
  s32 low, high, middle;
  s64 middle_timestamp, frame_number;

  assert (video_plex != NULL);
  if (timestamp == AV_NOPTS_VALUE)
    return -1;

  platform_mutex_lock (video_plex->timestamp_mutex);

  // Decoded presentation timestamps are recorded in frame order. Literaly
  // binary search
  low = 0;
  high = video_plex->frame_timestamps->len;
  while (low < high)
    {
      middle = low + (high - low) / 2;
      middle_timestamp
          = *(s64 *)dyn_arr_get (video_plex->frame_timestamps, middle);

      if (middle_timestamp < timestamp)
        low = middle + 1;
      else
        high = middle;
    }

  if (low == video_plex->frame_timestamps->len
      || *(s64 *)dyn_arr_get (video_plex->frame_timestamps, low) != timestamp)
    frame_number = -1;
  else
    frame_number = low;

  platform_mutex_unlock (video_plex->timestamp_mutex);

  return frame_number;
}

s64
video_frame_timestamp (VideoPlex *video_plex, s64 frame_number)
{
  s64 timestamp;

  assert (video_plex != NULL && frame_number >= 0 && frame_number <= INT32_MAX
          && video_plex->timestamp_mutex != NULL);

  platform_mutex_lock (video_plex->timestamp_mutex);
  if (frame_number < video_plex->frame_timestamps->len)
    timestamp = *(s64 *)dyn_arr_get (video_plex->frame_timestamps,
                                     (s32)frame_number);
  else
    timestamp = AV_NOPTS_VALUE;
  platform_mutex_unlock (video_plex->timestamp_mutex);

  return timestamp;
}

void
video_record_frame_timestamp (VideoPlex *video_plex, s64 frame_number)
{
  s64 timestamp;

  assert (video_plex != NULL && frame_number >= 0 && frame_number <= INT32_MAX
          && video_plex->timestamp_mutex != NULL);

  timestamp = video_plex->frame->best_effort_timestamp;
  platform_mutex_lock (video_plex->timestamp_mutex);
  assert (frame_number <= video_plex->frame_timestamps->len);

  if (frame_number == video_plex->frame_timestamps->len)
    dyn_arr_push (video_plex->frame_timestamps, &timestamp);
  else
    dyn_arr_set (video_plex->frame_timestamps, (s32)frame_number, &timestamp);

  platform_mutex_unlock (video_plex->timestamp_mutex);
}
