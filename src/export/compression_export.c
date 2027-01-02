#include "export.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <dav1d/compression_data.h>
#include <libavutil/frame.h>

#include "arena.h"
#include "decode.h"

local bool
range_valid (u64 total, u32 offset, u32 count, u64 element_size)
{
  return count == 0
             ? offset == 0
             : offset >= sizeof (Dav1dCompressionData) && offset <= total
                   && (u64)count <= (total - offset) / element_size;
}

local bool
write_frame_data (FILE *output, const AVFrame *frame, u64 frame_number)
{
  AVFrameSideData *side_data;
  Dav1dCompressionData header = { 0 };
  const Dav1dCompressionBlock *blocks = NULL;
  const Dav1dCompressionPartition *partitions = NULL;
  const Dav1dCompressionTransform *transforms = NULL;
  const Dav1dCompressionGlobalMotion *global_motion = NULL;
  u64 i;

  side_data = av_frame_get_side_data (frame, AV_FRAME_DATA_AV1_COMPRESSION);
  if (side_data != NULL)
    {
      if (side_data->size < sizeof (header))
        return false;
      memcpy (&header, side_data->data, sizeof (header));
      if (header.version != DAV1D_COMPRESSION_DATA_VERSION
          || header.total_size > side_data->size
          || header.total_size < sizeof (header)
          || !range_valid (header.total_size, header.blocks_offset,
                           header.n_blocks, sizeof (*blocks))
          || !range_valid (header.total_size, header.partitions_offset,
                           header.n_partitions, sizeof (*partitions))
          || !range_valid (header.total_size, header.transforms_offset,
                           header.n_transforms, sizeof (*transforms))
          || !range_valid (header.total_size, header.global_motion_offset,
                           header.n_global_motion, sizeof (*global_motion)))
        return false;

      if (header.blocks_offset)
        blocks = (const void *)(side_data->data + header.blocks_offset);
      if (header.partitions_offset)
        partitions
            = (const void *)(side_data->data + header.partitions_offset);
      if (header.transforms_offset)
        transforms
            = (const void *)(side_data->data + header.transforms_offset);
      if (header.global_motion_offset)
        global_motion
            = (const void *)(side_data->data + header.global_motion_offset);
    }

  if (fprintf (output,
               "FRAME %llu PTS %lld SIZE %d %d BLOCKS %u PARTITIONS %u "
               "TRANSFORMS %u GLOBAL_MOTION %u\n",
               (unsigned long long)frame_number, (long long)frame->pts,
               frame->width, frame->height, header.n_blocks,
               header.n_partitions, header.n_transforms,
               header.n_global_motion)
      < 0)
    return false;

  for (i = 0; i < header.n_global_motion; i++)
    if (fprintf (output, "GM %u %u %u %u %d %d %d %d %d %d\n",
                 global_motion[i].reference, global_motion[i].reference_slot,
                 global_motion[i].order_hint, global_motion[i].type,
                 global_motion[i].matrix[0], global_motion[i].matrix[1],
                 global_motion[i].matrix[2], global_motion[i].matrix[3],
                 global_motion[i].matrix[4], global_motion[i].matrix[5])
        < 0)
      return false;

  for (i = 0; i < header.n_partitions; i++)
    if (fprintf (output, "PART %u %u %u %u %u %u %u\n", partitions[i].x,
                 partitions[i].y, partitions[i].w, partitions[i].h,
                 partitions[i].level, partitions[i].partition,
                 partitions[i].forced)
        < 0)
      return false;

  for (i = 0; i < header.n_blocks; i++)
    {
      const Dav1dCompressionBlock *b = &blocks[i];
      if (fprintf (output,
                   "BLOCK %u %u %u %u %u %u %u %u %u "
                   "%d %d %d %d %d %d %d %d %d %d %d %d "
                   "%u %u %u %u %u %u %u %u %u\n",
                   b->x, b->y, b->w, b->h, b->partition, b->partition_level,
                   b->flags, b->prediction_mode[0], b->prediction_mode[1],
                   b->reference[0], b->reference[1], b->temporal_offset[0],
                   b->temporal_offset[1], b->motion_x[0], b->motion_y[0],
                   b->motion_x[1], b->motion_y[1], b->y_angle, b->uv_angle,
                   b->cfl_alpha[0], b->cfl_alpha[1], b->reference_slot[0],
                   b->reference_slot[1], b->reference_order_hint[0],
                   b->reference_order_hint[1], b->n_references,
                   b->palette_size[0], b->palette_size[1],
                   b->filter_intra_mode, b->motion_mode)
          < 0)
        return false;
      for (u32 plane = 0; plane < 3; plane++)
        {
          const u32 n = plane == 0 ? b->palette_size[0] : b->palette_size[1];
          if (!n)
            continue;
          if (fprintf (output, "PAL %u %u %u %u", b->x, b->y, plane, n) < 0)
            return false;
          for (u32 j = 0; j < n; j++)
            if (fprintf (output, " %u", b->palette[plane][j]) < 0)
              return false;
          if (fputc ('\n', output) == EOF)
            return false;
        }
    }

  for (i = 0; i < header.n_transforms; i++)
    if (fprintf (output, "TX %u %u %u %u %u %u %u\n", transforms[i].plane,
                 transforms[i].x, transforms[i].y, transforms[i].w,
                 transforms[i].h, transforms[i].type, transforms[i].skipped)
        < 0)
      return false;

  return fputs ("END_FRAME\n", output) >= 0;
}

bool
export_compression_data_to_stream (FILE *output, const char *video_file)
{
  Arena arena = { 0 };
  VideoPlex *video = NULL;
  bool flushing = false, success = false;
  u64 frame_number = 0;
  s32 decoder_threads;

  if (video_file == NULL || output == NULL)
    return false;
  arena_init (&arena, sizeof (VideoPlex) + _Alignof (VideoPlex));
  decoder_threads = platform_get_logical_core_count () - 3;
  if (decoder_threads < 1)
    decoder_threads = 1;
  video = init_video (&arena, (byte *)video_file, decoder_threads);
  if (video == NULL)
    goto done;

  if (fputs ("VIDEO_RECONSTRUCTION_AV1 1\n", output) < 0)
    goto done;

  for (;;)
    {
      s32 ret = avcodec_receive_frame (video->codec, video->frame);
      if (ret == 0)
        {
          if (!write_frame_data (output, video->frame, frame_number++))
            {
              fprintf (stderr,
                       "Invalid or unwritable AV1 compression data.\n");
              goto done;
            }
          av_frame_unref (video->frame);
          continue;
        }
      if (ret == AVERROR_EOF)
        break;
      if (ret != AVERROR (EAGAIN))
        {
          fprintf (stderr, "Could not receive decoded frame.\n");
          goto done;
        }
      if (flushing)
        break;

      ret = av_read_frame (video->fmt, video->packet);
      if (ret < 0)
        {
          flushing = true;
          ret = avcodec_send_packet (video->codec, NULL);
          if (ret < 0 && ret != AVERROR_EOF)
            goto done;
          continue;
        }
      if (video->packet->stream_index == video->video_stream)
        ret = avcodec_send_packet (video->codec, video->packet);
      else
        ret = 0;
      av_packet_unref (video->packet);
      if (ret < 0 && ret != AVERROR (EAGAIN))
        goto done;
    }

  success = fflush (output) == 0 && !ferror (output);

done:
  if (video != NULL)
    shutdown_video (video);
  arena_release (&arena);
  return success;
}

bool
export_compression_data_to (const char *video_file, const char *data_file)
{
  FILE *output;
  bool success;

  if (video_file == NULL || data_file == NULL)
    return false;

  output = fopen (data_file, "wb");
  if (output == NULL)
    {
      fprintf (stderr, "Could not open export file %s: %s\n", data_file,
               strerror (errno));
      return false;
    }

  success = export_compression_data_to_stream (output, video_file);
  if (fclose (output) != 0)
    success = false;

  return success;
}
