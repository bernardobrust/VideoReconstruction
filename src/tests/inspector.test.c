#define ASTF_STRIP_PREFIX
#include "astf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "basic.h"
#include "commands.h"
#include "export.h"
#include "frame_queue.h"
#include "input.h"
#include "operations.h"
#include "renderer.h"

typedef struct
{
  u32 x, y, w, h, partition, level, flags, y_mode, uv_mode;
  s32 ref0, ref1, offset0, offset1, mv0x, mv0y, mv1x, mv1y;
  s32 y_angle, uv_angle, cfl_u, cfl_v;
  u32 slot0, slot1, order0, order1, refs, y_palette, uv_palette;
  u32 filter_intra, motion_mode;
} ExportBlock;

local s32
inspector_read_export_frame (FILE *file, FrameQueueBlockRect **first_blocks,
                             s32 *first_block_count,
                             FrameQueueTransform **first_transforms,
                             s32 *first_transform_count, s32 *width,
                             s32 *height, u64 expected_frame)
{
  char line[4096], tag[16];
  unsigned long long frame_number;
  long long pts;
  u32 block_count, partition_count, transform_count, global_motion_count;
  u32 block_index = 0, partition_index = 0, transform_index = 0,
      global_motion_index = 0;
  ExportBlock block;
  FrameQueueBlockRect *saved_blocks = NULL;
  FrameQueueTransform *saved_transforms = NULL;
  u32 plane, x, y, w, h, type, skipped, level, partition, forced;
  u32 reference, slot, order_hint, motion_type, palette_plane, palette_count,
      palette_values[8];
  s32 matrix[6];
  char *cursor;
  s32 parsed_length;

  if (fgets (line, sizeof (line), file) == NULL)
    return feof (file) ? 0 : -1;
  if (sscanf (line,
              "FRAME %llu PTS %lld SIZE %d %d BLOCKS %u PARTITIONS %u "
              "TRANSFORMS %u GLOBAL_MOTION %u",
              &frame_number, &pts, width, height, &block_count,
              &partition_count, &transform_count, &global_motion_count)
      != 8)
    return -1;
  if (frame_number != expected_frame || *width <= 0 || *height <= 0)
    return -1;
  if (expected_frame == 0)
    {
      saved_blocks = calloc (block_count, sizeof (*saved_blocks));
      saved_transforms = calloc (transform_count, sizeof (*saved_transforms));
      if ((block_count > 0 && saved_blocks == NULL)
          || (transform_count > 0 && saved_transforms == NULL))
        return -1;
    }

  for (;;)
    {
      if (fgets (line, sizeof (line), file) == NULL)
        {
          free (saved_blocks);
          free (saved_transforms);
          return -1;
        }
      if (strncmp (line, "END_FRAME", 9) == 0)
        break;
      if (sscanf (line, "%15s", tag) != 1)
        {
          free (saved_blocks);
          free (saved_transforms);
          return -1;
        }

      if (strcmp (tag, "BLOCK") == 0)
        {
          if (sscanf (line,
                      "BLOCK %u %u %u %u %u %u %u %u %u %d %d %d %d %d %d %d "
                      "%d %d %d %d %d %u %u %u %u %u %u %u %u %u",
                      &block.x, &block.y, &block.w, &block.h, &block.partition,
                      &block.level, &block.flags, &block.y_mode,
                      &block.uv_mode, &block.ref0, &block.ref1, &block.offset0,
                      &block.offset1, &block.mv0x, &block.mv0y, &block.mv1x,
                      &block.mv1y, &block.y_angle, &block.uv_angle,
                      &block.cfl_u, &block.cfl_v, &block.slot0, &block.slot1,
                      &block.order0, &block.order1, &block.refs,
                      &block.y_palette, &block.uv_palette, &block.filter_intra,
                      &block.motion_mode)
                  != 30
              || block_index >= block_count)
            {
              free (saved_blocks);
              free (saved_transforms);
              return -1;
            }
          assert_true (block.w > 0 && block.h > 0);
          assert_true (block.partition <= DAV1D_COMPRESSION_PARTITION_V4);
          assert_true (block.refs <= 2);
          if ((block.flags & DAV1D_COMPRESSION_BLOCK_INTRA) != 0)
            {
              assert_true (block.y_mode
                           <= DAV1D_COMPRESSION_INTRA_CFL_OR_FILTER);
              assert_true (block.uv_mode
                           <= DAV1D_COMPRESSION_INTRA_CFL_OR_FILTER);
            }
          else
            assert_true (block.y_mode <= DAV1D_COMPRESSION_INTER_NEW_NEW);
          if (saved_blocks != NULL)
            {
              FrameQueueBlockRect *saved = &saved_blocks[block_index];
              saved->x = (u16)block.x;
              saved->y = (u16)block.y;
              saved->w = (u16)block.w;
              saved->h = (u16)block.h;
              saved->flags = (u8)block.flags;
              saved->prediction_mode[0] = (u8)block.y_mode;
              saved->prediction_mode[1] = (u8)block.uv_mode;
              saved->partition = (u8)block.partition;
              saved->partition_level = (u8)block.level;
              saved->reference[0] = (s8)block.ref0;
              saved->reference[1] = (s8)block.ref1;
              saved->temporal_offset[0] = (s16)block.offset0;
              saved->temporal_offset[1] = (s16)block.offset1;
              saved->reference_slot[0] = (u8)block.slot0;
              saved->reference_slot[1] = (u8)block.slot1;
              saved->n_references = (u8)block.refs;
            }
          ++block_index;
        }
      else if (strcmp (tag, "PART") == 0)
        {
          if (sscanf (line, "PART %u %u %u %u %u %u %u", &x, &y, &w, &h,
                      &level, &partition, &forced)
                  != 7
              || partition_index >= partition_count)
            {
              free (saved_blocks);
              free (saved_transforms);
              return -1;
            }
          assert_true (partition <= DAV1D_COMPRESSION_PARTITION_V4);
          assert_true (forced <= 1);
          ++partition_index;
        }
      else if (strcmp (tag, "TX") == 0)
        {
          if (sscanf (line, "TX %u %u %u %u %u %u %u", &plane, &x, &y, &w, &h,
                      &type, &skipped)
                  != 7
              || transform_index >= transform_count || plane > 2 || w == 0
              || h == 0 || type > DAV1D_COMPRESSION_TX_WHT_WHT)
            {
              free (saved_blocks);
              free (saved_transforms);
              return -1;
            }
          if (saved_transforms != NULL)
            {
              saved_transforms[transform_index].plane = (u8)plane;
              saved_transforms[transform_index].x = (u16)x;
              saved_transforms[transform_index].y = (u16)y;
              saved_transforms[transform_index].w = (u16)w;
              saved_transforms[transform_index].h = (u16)h;
              saved_transforms[transform_index].type = (u8)type;
              saved_transforms[transform_index].skipped = (u8)skipped;
            }
          assert_true (skipped <= 1);
          ++transform_index;
        }
      else if (strcmp (tag, "GM") == 0)
        {
          if (sscanf (line, "GM %u %u %u %u %d %d %d %d %d %d", &reference,
                      &slot, &order_hint, &motion_type, &matrix[0], &matrix[1],
                      &matrix[2], &matrix[3], &matrix[4], &matrix[5])
                  != 10
              || global_motion_index >= global_motion_count)
            {
              free (saved_blocks);
              free (saved_transforms);
              return -1;
            }
          ++global_motion_index;
        }
      else if (strcmp (tag, "PAL") == 0)
        {
          if (sscanf (line, "PAL %u %u %u %u", &x, &y, &palette_plane,
                      &palette_count)
                  != 4
              || palette_plane > 2 || palette_count > 8)
            {
              free (saved_blocks);
              free (saved_transforms);
              return -1;
            }
          cursor = line;
          for (u32 i = 0; i < 4; ++i)
            {
              while (*cursor != '\0' && *cursor != ' ')
                ++cursor;
              while (*cursor == ' ')
                ++cursor;
              if (*cursor == '\0')
                {
                  free (saved_blocks);
                  free (saved_transforms);
                  return -1;
                }
            }
          for (u32 i = 0; i < palette_count; ++i)
            if (sscanf (cursor, "%u%n", &palette_values[i], &parsed_length)
                != 1)
              {
                free (saved_blocks);
                free (saved_transforms);
                return -1;
              }
            else
              cursor += parsed_length;
          assert_true (palette_count <= 8);
        }
    }

  if (block_index != block_count || partition_index != partition_count
      || transform_index != transform_count
      || global_motion_index != global_motion_count)
    {
      free (saved_blocks);
      free (saved_transforms);
      return -1;
    }
  if (expected_frame == 0)
    {
      *first_blocks = saved_blocks;
      *first_block_count = (s32)block_count;
      *first_transforms = saved_transforms;
      *first_transform_count = (s32)transform_count;
    }

  (void)pts;
  return 1;
}

local void
inspector_render_export_views (Arena *arena, RendererPlex *source,
                               const FrameQueueBlockRect *blocks,
                               s32 block_count,
                               const FrameQueueTransform *transforms,
                               s32 transform_count)
{
  RendererPlex *destination;
  OperationsRenderState state = { 0 };
  FrameInfo frame_info = { -1, 0, source->w, source->h, 0.0 };
  AVMotionVector selected = { 0 };
  OperationsBlockDetails details;
  const FrameQueueTransform *expected_transform = NULL;
  InspectorDataView view;
  u32 pixel, expected, value;
  s32 sample_x, sample_y, r, g, b;
  bool found_intra = false;

  destination = init_renderer (arena, source->w, source->h);
  assert_not_null (destination);
  operations_init (source, arena);
  state.zoom_w = source->w;
  state.zoom_h = source->h;
  sample_x = source->w / 2;
  sample_y = source->h / 2;
  pixel = source->image_buffer[(u64)sample_y * source->w + sample_x];
  r = (pixel >> 16) & 0xFF;
  g = (pixel >> 8) & 0xFF;
  b = pixel & 0xFF;

  for (view = INSPECTOR_DATA_Y; view <= INSPECTOR_DATA_V; ++view)
    {
      state.data_view = view;
      operations_render_frame (source, NULL, 0, blocks, block_count,
                               destination, NULL, &state, &frame_info);
      if (view == INSPECTOR_DATA_Y)
        value = (77 * r + 150 * g + 29 * b) >> 8;
      else if (view == INSPECTOR_DATA_U)
        value = (u32)clamp_s32 (128 + (-43 * r - 85 * g + 128 * b) / 256, 0,
                                255);
      else
        value = (u32)clamp_s32 (128 + (128 * r - 107 * g - 21 * b) / 256, 0,
                                255);
      expected = rgba (value, value, value, 255);
      assert_equal (
          expected,
          destination->image_buffer[(u64)sample_y * source->w + sample_x]);
    }

  for (s32 i = 0; i < block_count; ++i)
    if ((blocks[i].flags & DAV1D_COMPRESSION_BLOCK_INTRA) != 0)
      {
        sample_x = blocks[i].x + blocks[i].w / 2;
        sample_y = blocks[i].y + blocks[i].h / 2;
        if (sample_x >= source->w || sample_y < 16 || sample_y >= source->h)
          continue;

        state.data_view = INSPECTOR_DATA_INTRA_PREDICTION;
        operations_render_frame (source, NULL, 0, blocks, block_count,
                                 destination, NULL, &state, &frame_info);
        pixel = source->image_buffer[(u64)sample_y * source->w + sample_x];
        expected = interpolate_color_br (
            (f32)MIN (blocks[i].prediction_mode[0],
                      DAV1D_COMPRESSION_INTRA_CFL_OR_FILTER)
            / DAV1D_COMPRESSION_INTRA_CFL_OR_FILTER);
        expected
            = blend_rgba_pixel ((expected & 0x00FFFFFF) | 0x80000000, pixel);
        assert_equal (
            expected,
            destination->image_buffer[(u64)sample_y * source->w + sample_x]);
        found_intra = true;
        break;
      }
  assert_true (found_intra);

  selected.dst_x = (s16)blocks[0].x;
  selected.dst_y = (s16)blocks[0].y;
  selected.w = (u8)blocks[0].w;
  selected.h = (u8)blocks[0].h;
  operations_get_block_details (&selected, blocks, block_count, transforms,
                                transform_count, &details);
  assert_true (details.has_compression_block);
  assert_equal ((u32)blocks[0].flags, (u32)details.flags);
  assert_equal ((u32)blocks[0].prediction_mode[0],
                (u32)details.prediction_mode[0]);
  assert_equal ((u32)blocks[0].partition, (u32)details.partition);
  for (s32 i = 0; i < transform_count; ++i)
    if (transforms[i].plane == 0 && !transforms[i].skipped
        && selected.dst_x + selected.w / 2 >= transforms[i].x
        && selected.dst_x + selected.w / 2 < transforms[i].x + transforms[i].w
        && selected.dst_y + selected.h / 2 >= transforms[i].y
        && selected.dst_y + selected.h / 2 < transforms[i].y + transforms[i].h)
      {
        expected_transform = &transforms[i];
        break;
      }
  assert_equal ((u32)(expected_transform != NULL), (u32)details.has_transform);
  if (expected_transform != NULL)
    {
      assert_equal ((u32)expected_transform->type,
                    (u32)details.transform_type);
      assert_equal ((u32)expected_transform->w, (u32)details.transform_w);
      assert_equal ((u32)expected_transform->h, (u32)details.transform_h);
    }
}

local void
inspector_generated_video_test (const char *path)
{
  start_test_suite (path);

  Arena arena = { 0 };
  FILE *export_file;
  FrameQueueBlockRect *blocks = NULL;
  FrameQueueTransform *transforms = NULL;
  RendererPlex *source;
  u64 frame_count = 0, arena_capacity;
  s32 block_count = 0, transform_count = 0, width = 0, height = 0, status;
  char line[64];

  export_file = tmpfile ();
  assert_not_null (export_file);
  assert_true (export_compression_data_to_stream (export_file, path));
  rewind (export_file);
  assert_not_null (fgets (line, sizeof (line), export_file));
  assert_equal (0, strcmp (line, "VIDEO_RECONSTRUCTION_AV1 1\n"));

  while ((status = inspector_read_export_frame (
              export_file, &blocks, &block_count, &transforms,
              &transform_count, &width, &height, frame_count))
         == 1)
    ++frame_count;
  assert_equal (0, status);
  assert_true (frame_count > 0);
  assert_true (blocks != NULL && block_count > 0);

  arena_capacity = operations_memory_required (width, height)
                   + (u64)width * height * sizeof (u32) * 2
                   + (u64)block_count * sizeof (*blocks)
                   + (u64)transform_count * sizeof (*transforms)
                   + 16 * 1024 * 1024;
  arena_init (&arena, arena_capacity);
  source = init_renderer (&arena, width, height);
  assert_not_null (source);
  for (s32 y = 0; y < height; ++y)
    for (s32 x = 0; x < width; ++x)
      source->image_buffer[(u64)y * width + x]
          = rgba ((u32)(x * 255 / width), (u32)(y * 255 / height),
                  (u32)((x + y) * 127 / (width + height)), 255);
  inspector_render_export_views (&arena, source, blocks, block_count,
                                 transforms, transform_count);

  free (blocks);
  free (transforms);
  fclose (export_file);
  arena_release (&arena);

  retrieve_results ();
}

local void
inspector_generated_videos_test (void)
{
  start_test_suite ("Generated video exports drive coherent inspector views");

  static const char *const videos[] = {
    "test_files/videos/banana_translation.mkv",
    "test_files/videos/blurry_ball_moving_right.mkv",
    "test_files/videos/crossing_different_squares.mkv",
    "test_files/videos/crossing_identical_squares.mkv",
    "test_files/videos/different_speeds.mkv",
    "test_files/videos/identical_motion.mkv",
    "test_files/videos/occlusion.mkv",
    "test_files/videos/rotating_ellipse.mkv",
    "test_files/videos/square_bouncing.mkv",
    "test_files/videos/square_expand_contract.mkv",
    "test_files/videos/square_moving_right.mkv",
    "test_files/videos/square_to_triangle.mkv",
    "test_files/videos/stationary_square_moving_gradient.mkv",
  };

  for (u32 i = 0; i < sizeof (videos) / sizeof (videos[0]); ++i)
    inspector_generated_video_test (videos[i]);

  end_group ();
}

local void
inspector_data_view_command_test (void)
{
  start_test_suite ("Command palette selects the rendered data view");

  PlatformState platform_state = { 0 };
  OperationsRenderState render_state = { 0 };
  Arena arena = { 0 };
  RendererPlex *renderer;

  arena_init (&arena, 64 * 1024);
  renderer = init_renderer (&arena, 32, 32);
  assert_not_null (renderer);
  operations_init (renderer, &arena);

  input_set_key_pressed (CTRL);
  input_set_key_pressed (P);
  assert_true (commands_process_input (&platform_state, 1));
  input_set_key_released (P);
  input_set_key_released (CTRL);
  assert_true (commands_is_open ());
  for (s32 i = 0; i < 5; ++i)
    {
      input_set_key_pressed (DOWN);
      assert_true (commands_process_input (&platform_state, 1));
      input_set_key_released (DOWN);
    }
  input_set_key_pressed (ENTER);
  assert_true (commands_process_input (&platform_state, 1));
  input_set_key_released (ENTER);
  assert_false (commands_is_open ());

  operations_get_render_state (&render_state, 0);
  assert_equal (INSPECTOR_DATA_INTRA_PREDICTION, render_state.data_view);
  arena_release (&arena);

  retrieve_results ();
}

void
inspector_all_tests (void)
{
  start_group ("Inspector Integration Tests");
  inspector_data_view_command_test ();
  inspector_generated_videos_test ();
  end_group ();
}
