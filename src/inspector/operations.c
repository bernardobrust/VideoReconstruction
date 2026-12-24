#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "basic.h"
#include "colors.h"
#include "commands.h"
#include "dyn_arr.h"
#include "input.h"
#include "motion_vectors.h"
#include "operations.h"
#include "performance.h"
#include "platform.h"
#include "playback.h"
#include "renderer.h"
#include "renderer_pool.h"
#include "split_screen.h"

f64 playback_speed = 1.0, speed_step = 0.125;
bool fullscreen = false, slow_down, speed_up;

typedef struct
{
  s32 x, y, w, h;
} ZoomRect;

typedef struct
{
  ZoomRect *items;
  s32 len, cap;
} ZoomStack;

enum
{
  MAX_ZOOM_LEVELS = 16
};

ZoomStack zoom_stack[2] = { 0 };
u32 *clean_frame_buffer = NULL, *overlay_frame_buffer = NULL;
s32 *scale_x_map = NULL;
RendererPlex *current_renderer = NULL;
persist FrameInfo current_frame_info = { -1, AV_NOPTS_VALUE, 0, 0, 0.0 };
global bool block_inspection_open = false;
global bool temporal_coherence_enabled = true;
global AVMotionVector inspected_block = { 0 };
global s32 inspection_pane = 0;
global OperationsBlockRect inspected_blocks[OPERATIONS_MAX_INSPECTED_BLOCKS];
global s32 inspected_block_count = 0;
global s32 inspected_block_change = OPERATIONS_BLOCK_CHANGE_NONE;
global s32 inspected_changed_block_count = 0;
global AVMotionVector tracked_block = { 0 };
global s64 tracked_frame_number = -1;
global bool inspected_block_tracking = false;

bool is_panning = false, needs_paused_redraw = true;
bool show_data_overlay[2] = { true, true };
AVMotionVector *current_motion_vectors = NULL;
s32 current_motion_vector_count = 0, current_motion_vector_capacity = 0;
s32 pan_start_x = 0, pan_start_y = 0;
ZoomRect pan_start_zoom[2];

local void zoom_process_input (InspectorPlayback *playback);
local void zoom_match_pane (s32 source, s32 target);
local void scale_image_rows (void *arg, s32 first_row, s32 end_row);
local void scale_image_region (u32 *src, s32 src_w, s32 src_h, s32 zx, s32 zy,
                               s32 zw, s32 zh, u32 *dst, s32 dst_w, s32 dst_h,
                               RendererPool *pool);
local void operations_draw_inspected_block (RendererPlex *renderer,
                                            const OperationsBlockRect *block,
                                            bool emphasize,
                                            s32 crop_x, s32 crop_y, s32 crop_w,
                                            s32 crop_h, s32 view_h);
local void operations_draw_inspected_blocks (
    RendererPlex *renderer, bool inspection_open,
    const OperationsBlockRect *blocks, s32 block_count, bool emphasize,
    s32 crop_x, s32 crop_y, s32 crop_w, s32 crop_h, s32 view_h);
local void operations_track_block (s32 pane, s64 frame_number,
                                   const AVMotionVector *motion_vectors,
                                   s32 motion_vector_count,
                                   const FrameQueueBlockRect *blocks,
                                   s32 block_count);
local void operations_follow_inspected_block (s32 pane,
                                              const AVMotionVector *block);
local void operations_draw_block_inspection_panel (
    RendererPlex *renderer, bool inspection_open, const AVMotionVector *block,
    s32 block_change, s32 changed_block_count, s64 frame_number);

local void
add_array_size (u64 *total, u64 count, u64 element_size)
{
  assert (element_size > 0);
  assert (count <= (UINT64_MAX - *total) / element_size);

  *total += count * element_size;
}

u64
operations_memory_required (s32 w, s32 h)
{
  assert (w > 0 && h > 0);
  assert ((u64)w <= UINT64_MAX / (u64)h / sizeof (u32));

  u64 pixels = (u64)w * (u64)h, total = 128;
  add_array_size (&total, 1, sizeof (RendererPlex));
  add_array_size (&total, pixels * 3, sizeof (u32));
  add_array_size (&total, (u64)w, sizeof (s32));
  add_array_size (&total, 2 * MAX_ZOOM_LEVELS, sizeof (ZoomRect));

  return total;
}

local void
push_zoom (ZoomRect rect, s32 pane)
{
  assert (pane >= 0 && pane < 2);

  if (zoom_stack[pane].len >= zoom_stack[pane].cap)
    {
      assert (zoom_stack[pane].len > 1);

      memmove (zoom_stack[pane].items + 1, zoom_stack[pane].items + 2,
               (zoom_stack[pane].len - 2) * sizeof (*zoom_stack[pane].items));
      --zoom_stack[pane].len;
    }

  zoom_stack[pane].items[zoom_stack[pane].len++] = rect;
}

local ZoomRect
get_current_zoom (s32 pane)
{
  assert (pane >= 0 && pane < 2);

  if (zoom_stack[pane].len > 0)
    return zoom_stack[pane].items[zoom_stack[pane].len - 1];

  ZoomRect def = { 0, 0, current_renderer ? current_renderer->w : 0,
                   current_renderer ? current_renderer->h : 0 };

  return def;
}

void
operations_init (RendererPlex *renderer, Arena *arena)
{
  assert (renderer != NULL && arena != NULL);

  current_renderer = renderer;

  u64 buffer_size
      = (u64)renderer->w * (u64)renderer->h * sizeof (*clean_frame_buffer);
  clean_frame_buffer = arena_alloc (arena, buffer_size, _Alignof (u32));
  overlay_frame_buffer = arena_alloc (arena, buffer_size, _Alignof (u32));
  scale_x_map = arena_alloc (arena, (u64)renderer->w * sizeof (*scale_x_map),
                             _Alignof (s32));
  zoom_stack[0].cap = MAX_ZOOM_LEVELS;
  zoom_stack[1].cap = MAX_ZOOM_LEVELS;
  zoom_stack[0].items = arena_alloc (
      arena, (u64)zoom_stack[0].cap * sizeof (*zoom_stack[0].items),
      _Alignof (ZoomRect));
  zoom_stack[1].items = arena_alloc (
      arena, (u64)zoom_stack[1].cap * sizeof (*zoom_stack[1].items),
      _Alignof (ZoomRect));
  zoom_stack[0].len = 0;
  zoom_stack[1].len = 0;

  assert (clean_frame_buffer != NULL && overlay_frame_buffer != NULL
          && scale_x_map != NULL && zoom_stack[0].items != NULL
          && zoom_stack[1].items != NULL);

  ZoomRect base_rect = { 0, 0, renderer->w, renderer->h };
  push_zoom (base_rect, 0);
  push_zoom (base_rect, 1);

  is_panning = false;
  needs_paused_redraw = true;
}

void
operations_set_fullscreen (bool enabled)
{
  fullscreen = enabled;
}

s32
inspector_ui_scale (const RendererPlex *renderer)
{
  assert (renderer != NULL);

  return MAX (1, MIN (renderer->w, renderer->h) / 540);
}

s32
inspector_ui_measure (const RendererPlex *renderer, s32 base_pixels)
{
  assert (renderer != NULL && base_pixels >= 0);

  if (base_pixels == 0)
    return 0;

  // Base measurements are calibrated for a 1080-pixel-tall window
  return MAX (1, (base_pixels * inspector_ui_scale (renderer) + 1) / 2);
}

void
operations_set_paused_frame_info (const FrameInfo *frame_info)
{
  assert (frame_info != NULL);

  current_frame_info = *frame_info;
}

void
process_input (PlatformState *p, InspectorPlayback *playback)
{
  bool split_input_changed, timeline_changed;

  assert (playback != NULL);

  if (commands_process_input (p, playback->video->stream->nb_frames))
    return;

  split_input_changed = split_screen_process_input (
      current_renderer ? current_renderer->w : 0);
  timeline_changed = timeline_process_input (!split_screen_is_enabled ());
  if (split_input_changed || timeline_changed)
    needs_paused_redraw = true;

  if (input_is_key_pressed (ESC))
    platform_stop (p);

  if (input_is_key_just_pressed (S))
    {
      split_screen_toggle ();
      needs_paused_redraw = true;
#ifndef NDEBUG
      printf ("Split screen %s\n",
              split_screen_is_enabled () ? "enabled" : "disabled");
#endif
    }

  if (input_is_key_just_pressed (M))
    {
      split_screen_toggle_mirror ();
#ifndef NDEBUG
      printf ("Mirror mode %s\n",
              split_screen_is_mirrored () ? "enabled" : "disabled");
#endif
    }

  if (input_is_key_just_pressed (A) && split_screen_is_enabled ())
    {
      s32 pane;

      pane = split_screen_get_selected_pane ();
      split_screen_adjust_panes ();
      zoom_match_pane (pane, 1 - pane);
      show_data_overlay[1 - pane] = show_data_overlay[pane];
    }

  if (input_is_key_just_pressed (F))
    {
      fullscreen = !fullscreen;
      platform_set_fullscreen (p, fullscreen);
#ifndef NDEBUG
      printf ("Fullscreen %s\n", fullscreen ? "enabled" : "disabled");
#endif
    }

  if (input_is_key_just_pressed (T))
    {
      s32 pane;

      pane
          = split_screen_is_enabled () ? split_screen_get_selected_pane () : 0;
      show_data_overlay[pane] = !show_data_overlay[pane];
      if (split_screen_is_mirrored ())
        show_data_overlay[1 - pane] = !show_data_overlay[1 - pane];
      needs_paused_redraw = true;
#ifndef NDEBUG
      printf ("Motion-vector overlay %s\n",
              show_data_overlay[pane] ? "enabled" : "disabled");
#endif
    }

  speed_up = input_is_key_just_pressed (UP);
  if (speed_up)
    {
      playback_speed += speed_step;
#ifndef NDEBUG
      printf ("Playback speed increased to: %f\n", playback_speed);
#endif
    }

  slow_down = input_is_key_just_pressed (DOWN);
  if (slow_down)
    {
      playback_speed = MAX (speed_step, playback_speed - speed_step);
#ifndef NDEBUG
      printf ("Playback speed decreased to: %f\n", playback_speed);
#endif
    }

  zoom_process_input (playback);
}

void
operations_on_frame_decoded (RendererPlex *renderer,
                             const AVMotionVector *motion_vectors,
                             s32 motion_vector_count,
                             const FrameQueueBlockRect *blocks, s32 block_count,
                             s64 frame_number)
{
  AVMotionVector *resized;

  if (!clean_frame_buffer || !renderer)
    return;

  memcpy (clean_frame_buffer, renderer->image_buffer,
          renderer->w * renderer->h * sizeof (u32));
  assert (motion_vector_count >= 0
          && (motion_vectors != NULL || motion_vector_count == 0));

  if (motion_vector_count > current_motion_vector_capacity)
    {
      resized = realloc (current_motion_vectors,
                         (u64)motion_vector_count * sizeof (*resized));
      assert (resized != NULL);
      current_motion_vectors = resized;
      current_motion_vector_capacity = motion_vector_count;
    }
  if (motion_vector_count > 0)
    memcpy (current_motion_vectors, motion_vectors,
            (u64)motion_vector_count * sizeof (*motion_vectors));

  current_motion_vector_count = motion_vector_count;
  if (!split_screen_is_enabled ())
    operations_track_block (0, frame_number, motion_vectors,
                            motion_vector_count, blocks, block_count);
}

void
operations_track_inspected_block (s32 pane, s64 frame_number,
                                  const AVMotionVector *motion_vectors,
                                  s32 motion_vector_count,
                                  const FrameQueueBlockRect *blocks,
                                  s32 block_count)
{
  assert (pane >= 0 && pane < 2 && frame_number >= 0
          && (motion_vectors != NULL || motion_vector_count == 0)
          && motion_vector_count >= 0 && (blocks != NULL || block_count == 0)
          && block_count >= 0);

  operations_track_block (pane, frame_number, motion_vectors,
                          motion_vector_count, blocks, block_count);
}

local s64
operations_block_overlap (s32 ax, s32 ay, s32 aw, s32 ah, s32 bx, s32 by,
                          s32 bw, s32 bh)
{
  s32 left, top, right, bottom;

  left = MAX (ax, bx);
  top = MAX (ay, by);
  right = MIN (ax + aw, bx + bw);
  bottom = MIN (ay + ah, by + bh);

  return right > left && bottom > top ? (s64)(right - left) * (bottom - top)
                                      : 0;
}

local void
operations_follow_inspected_block (s32 pane, const AVMotionVector *block)
{
  s32 first_pane, pane_count, action_pane, max_x, max_y, old_x, old_y;
  s64 center_x, center_y;
  ZoomRect zoom;

  assert (pane >= 0 && pane < 2 && block != NULL && current_renderer != NULL);

  first_pane = split_screen_is_enabled () && split_screen_is_mirrored () ? 0
                                                                          : pane;
  pane_count = split_screen_is_enabled () && split_screen_is_mirrored () ? 2
                                                                         : 1;
  center_x = (s64)block->dst_x + block->w / 2;
  center_y = (s64)block->dst_y + block->h / 2;
  for (action_pane = first_pane; action_pane < first_pane + pane_count;
       ++action_pane)
    {
      if (zoom_stack[action_pane].len == 0)
        continue;

      zoom = get_current_zoom (action_pane);
      old_x = zoom.x;
      old_y = zoom.y;
      max_x = current_renderer->w - zoom.w;
      max_y = current_renderer->h - zoom.h;
      zoom.x = clamp_s32 ((s32)(center_x - zoom.w / 2), 0, max_x);
      zoom.y = clamp_s32 ((s32)(center_y - zoom.h / 2), 0, max_y);
      if (zoom.x != old_x || zoom.y != old_y)
        {
          zoom_stack[action_pane].items[zoom_stack[action_pane].len - 1]
              = zoom;
          needs_paused_redraw = true;
        }
    }
}

local void
operations_track_block (s32 pane, s64 frame_number,
                        const AVMotionVector *motion_vectors,
                        s32 motion_vector_count,
                        const FrameQueueBlockRect *blocks, s32 block_count)
{
  AVMotionVector candidates[OPERATIONS_MAX_INSPECTED_BLOCKS];
  AVMotionVector block_vector;
  const AVMotionVector *mv;
  s64 overlap, covered_area, old_area, candidate_area, largest_area;
  s32 candidate_count, i, j, pass, pass_count, same_size_candidate,
      merge_candidate;
  bool duplicate, changed;

  assert (pane >= 0 && pane < 2 && frame_number >= 0
          && (motion_vectors != NULL || motion_vector_count == 0)
          && motion_vector_count >= 0 && (blocks != NULL || block_count == 0)
          && block_count >= 0);

  if (!block_inspection_open || !inspected_block_tracking
      || pane != inspection_pane)
    return;
  if (frame_number <= tracked_frame_number)
    {
      if (frame_number < tracked_frame_number)
        tracked_frame_number = frame_number;
      return;
    }

  if (frame_number != tracked_frame_number + 1)
    {
      inspected_block_tracking = false;
      return;
    }

  old_area = (s64)tracked_block.w * tracked_block.h;
  for (pass = 0; pass < 2; ++pass)
    {
      covered_area = 0;
      candidate_count = 0;
      same_size_candidate = -1;
      merge_candidate = -1;
      largest_area = 0;
      pass_count = pass == 1 && block_count > 0 ? block_count
                                               : motion_vector_count;

      for (i = 0; i < pass_count; ++i)
        {
          if (pass == 1 && block_count > 0)
            {
              memset (&block_vector, 0, sizeof (block_vector));
              block_vector.dst_x = (s16)blocks[i].x;
              block_vector.dst_y = (s16)blocks[i].y;
              block_vector.src_x = (s16)blocks[i].x;
              block_vector.src_y = (s16)blocks[i].y;
              block_vector.w = (u8)blocks[i].w;
              block_vector.h = (u8)blocks[i].h;
              mv = &block_vector;
            }
          else
            mv = &motion_vectors[i];
          if (mv->w <= 0 || mv->h <= 0
              || (pass == 0 && mv->source >= 0))
            continue;

          if (pass == 0)
            overlap = operations_block_overlap (
                tracked_block.dst_x, tracked_block.dst_y, tracked_block.w,
                tracked_block.h, mv->src_x, mv->src_y, mv->w, mv->h);
          else
            overlap = operations_block_overlap (
                tracked_block.dst_x, tracked_block.dst_y, tracked_block.w,
                tracked_block.h, mv->dst_x, mv->dst_y, mv->w, mv->h);
          if (overlap == 0)
            continue;

          if (pass == 0)
            {
              duplicate = false;
              for (j = 0; j < candidate_count; ++j)
                if (candidates[j].dst_x == mv->dst_x
                    && candidates[j].dst_y == mv->dst_y
                    && candidates[j].w == mv->w && candidates[j].h == mv->h)
                  {
                    duplicate = true;
                    break;
                  }
              if (duplicate)
                continue;
            }

          if (candidate_count == OPERATIONS_MAX_INSPECTED_BLOCKS)
            continue;
          candidates[candidate_count] = *mv;
          covered_area += overlap;
          candidate_area = (s64)mv->w * mv->h;
          if (mv->w == tracked_block.w && mv->h == tracked_block.h)
            same_size_candidate = candidate_count;
          if (mv->w >= tracked_block.w && mv->h >= tracked_block.h
              && candidate_area > old_area && candidate_area > largest_area)
            {
              merge_candidate = candidate_count;
              largest_area = candidate_area;
            }
          ++candidate_count;
        }

      if (candidate_count > 0 && covered_area * 4 >= old_area * 3)
        break;
    }

  if (candidate_count == 0)
    {
      tracked_frame_number = frame_number;
      return;
    }

  changed = false;
  // Ignore incidental overlaps unless the candidates cover most of the block
  if (merge_candidate >= 0 && covered_area * 4 >= old_area * 3)
    {
      inspected_block_change = OPERATIONS_BLOCK_CHANGE_MERGE;
      inspected_changed_block_count = 1;
      inspected_block_count = 1;
      tracked_block = candidates[merge_candidate];
      inspected_block = candidates[merge_candidate];
      inspected_blocks[0] = (OperationsBlockRect){
        tracked_block.dst_x, tracked_block.dst_y, tracked_block.w,
        tracked_block.h
      };
      changed = true;
    }
  else if (covered_area * 4 >= old_area * 3)
    {
      inspected_block_count = 0;
      for (i = 0; i < candidate_count; ++i)
        if (candidates[i].w <= tracked_block.w
            && candidates[i].h <= tracked_block.h
            && (candidates[i].w < tracked_block.w
                || candidates[i].h < tracked_block.h))
          {
            if (inspected_block_count == OPERATIONS_MAX_INSPECTED_BLOCKS)
              break;
            inspected_blocks[inspected_block_count++] = (OperationsBlockRect){
              candidates[i].dst_x, candidates[i].dst_y, candidates[i].w,
              candidates[i].h
            };
          }
      if (inspected_block_count > 0)
        {
          inspected_block_change = OPERATIONS_BLOCK_CHANGE_SPLIT;
          inspected_changed_block_count = inspected_block_count;
          inspected_block = candidates[0];
          tracked_block = candidates[0];
          changed = true;
        }
      else if (same_size_candidate >= 0)
        {
          tracked_block = candidates[same_size_candidate];
          inspected_block = tracked_block;
          inspected_blocks[0] = (OperationsBlockRect){
            tracked_block.dst_x, tracked_block.dst_y, tracked_block.w,
            tracked_block.h
          };
          inspected_block_count = 1;
          inspected_block_change = OPERATIONS_BLOCK_CHANGE_NONE;
          inspected_changed_block_count = 0;
          operations_follow_inspected_block (pane, &tracked_block);
        }
    }
  tracked_frame_number = frame_number;
  if (changed)
    {
      inspected_block_tracking = false;
      operations_follow_inspected_block (pane, &tracked_block);
      timeline_pause ();
      needs_paused_redraw = true;
    }
}

void
operations_get_render_state (OperationsRenderState *state, s32 pane)
{
  assert (state != NULL);

  ZoomRect zoom;

  zoom = get_current_zoom (pane);
  state->zoom_x = zoom.x;
  state->zoom_y = zoom.y;
  state->zoom_w = zoom.w;
  state->zoom_h = zoom.h;
  state->show_data_overlay = show_data_overlay[pane];
  state->temporal_coherence_enabled = temporal_coherence_enabled;
  state->block_inspection_open = block_inspection_open;
  state->inspected_block = inspected_block;
  memcpy (state->inspected_blocks, inspected_blocks,
          (u64)inspected_block_count * sizeof (*inspected_blocks));
  state->inspected_block_count = inspected_block_count;
  state->block_change = inspected_block_change;
  state->changed_block_count = inspected_changed_block_count;
  state->pane = pane;
  state->inspection_pane = inspection_pane;
}

local void
draw_frame_info (RendererPlex *renderer, const FrameInfo *frame_info)
{
  assert (frame_info != NULL);

  char text[128];
  s32 i, x, y, scale;

  if (frame_info->frame_number < 0)
    return;

  if (frame_info->pts == AV_NOPTS_VALUE)
    snprintf (text, sizeof (text),
              "Frame: %lld PTS: N/A Resolution: %dx%d FPS: %.2f",
              (long long)frame_info->frame_number, frame_info->width,
              frame_info->height, frame_info->frame_rate);
  else
    snprintf (text, sizeof (text),
              "Frame: %lld PTS: %lld Resolution: %dx%d FPS: %.2f",
              (long long)frame_info->frame_number, (long long)frame_info->pts,
              frame_info->width, frame_info->height, frame_info->frame_rate);

  scale = inspector_ui_scale (renderer);
  x = inspector_ui_measure (renderer, 4);
  y = inspector_ui_measure (renderer, 4);
  for (i = 0; text[i] != '\0'; ++i)
    {
      draw_character (text[i], x + scale, y + scale, scale, 0xFF000000u,
                      renderer);
      draw_character (text[i], x, y, scale, INSPECTOR_COLOR_WHITE, renderer);
      x += RENDERER_FONT_5X7_ADVANCE * scale;
    }
}

local void
operations_draw_inspected_block (RendererPlex *renderer,
                                 const OperationsBlockRect *block,
                                 bool emphasize, s32 crop_x, s32 crop_y,
                                 s32 crop_w, s32 crop_h, s32 view_h)
{
  assert (renderer != NULL && block != NULL);

  s32 x, y, right, bottom, border_width;
  f32 scale_x, scale_y;
  u32 color;

  scale_x = (f32)renderer->w / crop_w;
  scale_y = (f32)view_h / crop_h;
  x = (s32)roundf ((block->x - crop_x) * scale_x);
  y = (s32)roundf ((block->y - crop_y) * scale_y);
  right = (s32)roundf ((block->x + block->w - crop_x) * scale_x)
          - 1;
  bottom = (s32)roundf ((block->y + block->h - crop_y) * scale_y) - 1;
  if (right < 0 || bottom < 0 || x >= renderer->w || y >= view_h)
    return;
  x = MAX (x, 0);
  y = MAX (y, 0);
  right = MIN (right, renderer->w - 1);
  bottom = MIN (bottom, view_h - 1);
  border_width = MIN (MAX (inspector_ui_measure (renderer, emphasize ? 4 : 2),
                           emphasize ? 5 : 3),
                      MIN (MAX (1, right - x + 1), MAX (1, bottom - y + 1)));
  color = INSPECTOR_COLOR_SELECTED_BLOCK;

  draw_rectangle (x, y, right, y + border_width - 1, color, renderer);
  draw_rectangle (x, bottom - border_width + 1, right, bottom, color,
                  renderer);
  draw_rectangle (x, y, x + border_width - 1, bottom, color, renderer);
  draw_rectangle (right - border_width + 1, y, right, bottom, color, renderer);
}

local void
operations_draw_inspected_blocks (RendererPlex *renderer,
                                  bool inspection_open,
                                  const OperationsBlockRect *blocks,
                                  s32 block_count, bool emphasize,
                                  s32 crop_x, s32 crop_y, s32 crop_w,
                                  s32 crop_h, s32 view_h)
{
  s32 i;

  assert (renderer != NULL && (blocks != NULL || block_count == 0)
          && block_count >= 0);

  if (!inspection_open)
    return;
  for (i = 0; i < block_count; ++i)
    operations_draw_inspected_block (renderer, &blocks[i], emphasize,
                                     crop_x, crop_y, crop_w, crop_h, view_h);
}

local void
operations_draw_panel_text (RendererPlex *renderer, const char *text, s32 x,
                            s32 y, s32 scale, s32 max_x, u32 color)
{
  assert (renderer != NULL && text != NULL && scale > 0);

  s32 i;

  for (i = 0; text[i] != '\0' && x + RENDERER_FONT_5X7_WIDTH * scale <= max_x;
       ++i)
    {
      draw_character (text[i], x, y, scale, color, renderer);
      x += RENDERER_FONT_5X7_ADVANCE * scale;
    }
}

local void
operations_draw_block_inspection_panel (RendererPlex *renderer,
                                        bool inspection_open,
                                        const AVMotionVector *block,
                                        s32 block_change,
                                        s32 changed_block_count,
                                        s64 frame_number)
{
  assert (renderer != NULL && block != NULL);

  char text[4][80];
  const char *reference_direction;
  f64 magnitude;
  s32 panel_top, scale, event_scale, margin, line_width, row, x, y, max_x,
      event_width, dx, dy;
  u32 background, border;

  if (!inspection_open)
    return;

  panel_top = renderer->h * 3 / 4;
  scale = inspector_ui_scale (renderer);
  margin = inspector_ui_measure (renderer, 8);
  line_width = inspector_ui_measure (renderer, 2);
  max_x = renderer->w - margin - RENDERER_FONT_5X7_WIDTH * scale;
  background = INSPECTOR_COLOR_PANEL_BACKGROUND;
  border = INSPECTOR_COLOR_PANEL_BORDER;

  dx = (s32)block->src_x - block->dst_x;
  dy = (s32)block->src_y - block->dst_y;
  magnitude = sqrt ((f64)dx * dx + (f64)dy * dy);
  reference_direction = block->source < 0   ? "PAST"
                        : block->source > 0 ? "FUTURE"
                                            : "UNKNOWN";
  snprintf (text[0], sizeof (text[0]), "BLOCK %u X %u REF %s",
            (unsigned)block->w, (unsigned)block->h, reference_direction);
  snprintf (text[1], sizeof (text[1]), "DST (%d %d) SRC (%d %d)", block->dst_x,
            block->dst_y, block->src_x, block->src_y);
  snprintf (text[2], sizeof (text[2]), "MV (%+d %+d) MAG %.2f", dx, dy,
            magnitude);
  if (block_change == OPERATIONS_BLOCK_CHANGE_SPLIT)
    snprintf (text[3], sizeof (text[3]), "SPLIT INTO %d BLOCKS",
              changed_block_count);
  else if (block_change == OPERATIONS_BLOCK_CHANGE_MERGE)
    snprintf (text[3], sizeof (text[3]), "MERGED INTO %d X %d BLOCK",
              block->w, block->h);
  else
    snprintf (text[3], sizeof (text[3]), "FOLLOWING FRAME %lld",
              (long long)frame_number);

  draw_rectangle (0, panel_top, renderer->w - 1, renderer->h - 1, background,
                  renderer);
  draw_rectangle (0, panel_top, renderer->w - 1,
                  MIN (renderer->h - 1, panel_top + line_width - 1), border,
                  renderer);

  x = margin;
  y = panel_top + margin;
  for (row = 0; row < 3; ++row)
    operations_draw_panel_text (renderer, text[row], x, y + row * 9 * scale,
                                scale, max_x, INSPECTOR_COLOR_WHITE);

  event_scale = scale;
  if (block_change != OPERATIONS_BLOCK_CHANGE_NONE)
    {
      event_scale = scale + 1;
      event_width = (s32)strlen (text[3]) * RENDERER_FONT_5X7_ADVANCE
                    * event_scale;
      if (event_width > renderer->w - 2 * margin)
        {
          event_scale = MAX (
              scale, (renderer->w - 2 * margin)
                         / ((s32)strlen (text[3]) * RENDERER_FONT_5X7_ADVANCE));
          event_width = (s32)strlen (text[3]) * RENDERER_FONT_5X7_ADVANCE
                        * event_scale;
        }
      x = MAX (margin, (renderer->w - event_width) / 2);
      operations_draw_panel_text (
          renderer, text[3], x, y + 3 * 9 * scale, event_scale,
          renderer->w - margin - RENDERER_FONT_5X7_WIDTH * event_scale,
          INSPECTOR_COLOR_SELECTED_BLOCK);
    }
  else
    operations_draw_panel_text (renderer, text[3], x, y + 3 * 9 * scale,
                                scale, max_x, INSPECTOR_COLOR_MUTED_TEXT);

  draw_character ('x', renderer->w - margin - RENDERER_FONT_5X7_WIDTH * scale,
                  panel_top + margin, scale, INSPECTOR_COLOR_WHITE, renderer);
}

void
operations_apply_zoom (RendererPlex *renderer, RendererPool *pool,
                       const OperationsRenderState *state,
                       const FrameInfo *frame_info)
{
  assert (state != NULL);
  assert (frame_info != NULL);

  s32 video_height;

  if (!clean_frame_buffer || !renderer)
    return;

  current_frame_info = *frame_info;

  memcpy (overlay_frame_buffer, clean_frame_buffer,
          (u64)renderer->w * renderer->h * sizeof (u32));
  video_height = state->block_inspection_open ? MAX (1, renderer->h * 3 / 4)
                                              : renderer->h;

  scale_image_region (overlay_frame_buffer, renderer->w, renderer->h,
                      state->zoom_x, state->zoom_y, state->zoom_w,
                      state->zoom_h, renderer->image_buffer, renderer->w,
                      video_height, pool);
  if (state->show_data_overlay)
    renderer_draw_motion_vectors (
        current_motion_vectors, current_motion_vector_count, renderer, pool,
        state->temporal_coherence_enabled, state->zoom_x, state->zoom_y,
        state->zoom_w, state->zoom_h, video_height);
  operations_draw_inspected_blocks (
      renderer, state->block_inspection_open, state->inspected_blocks,
      state->inspected_block_count,
      state->block_change != OPERATIONS_BLOCK_CHANGE_NONE, state->zoom_x,
      state->zoom_y, state->zoom_w, state->zoom_h, video_height);
  draw_frame_info (renderer, frame_info);
  operations_draw_block_inspection_panel (
      renderer, state->block_inspection_open, &state->inspected_block,
      state->block_change, state->changed_block_count,
      frame_info->frame_number);
}

void
operations_render_frame (const RendererPlex *source,
                         const AVMotionVector *motion_vectors,
                         s32 motion_vector_count, RendererPlex *destination,
                         RendererPool *pool,
                         const OperationsRenderState *state,
                         const FrameInfo *frame_info)
{
  u32 *source_buffer;
  s32 video_height;
  bool inspect_this_pane;

  assert (source != NULL && destination != NULL && state != NULL
          && frame_info != NULL && motion_vector_count >= 0
          && (motion_vectors != NULL || motion_vector_count == 0));

  inspect_this_pane = state->block_inspection_open
                      && (!split_screen_is_enabled ()
                          || state->pane == state->inspection_pane);
  source_buffer = source->image_buffer;
  if (state->show_data_overlay || inspect_this_pane)
    {
      memcpy (overlay_frame_buffer, source_buffer,
              (u64)source->w * source->h * sizeof (u32));
      source_buffer = overlay_frame_buffer;
    }

  video_height
      = inspect_this_pane ? MAX (1, destination->h * 3 / 4) : destination->h;

  scale_image_region (source_buffer, source->w, source->h, state->zoom_x,
                      state->zoom_y, state->zoom_w, state->zoom_h,
                      destination->image_buffer, destination->w, video_height,
                      pool);
  if (state->show_data_overlay)
    renderer_draw_motion_vectors (
        motion_vectors, motion_vector_count, destination, pool,
        state->temporal_coherence_enabled, state->zoom_x, state->zoom_y,
        state->zoom_w, state->zoom_h, video_height);
  operations_draw_inspected_blocks (
      destination, inspect_this_pane, state->inspected_blocks,
      state->inspected_block_count,
      state->block_change != OPERATIONS_BLOCK_CHANGE_NONE, state->zoom_x,
      state->zoom_y, state->zoom_w, state->zoom_h, video_height);
  draw_frame_info (destination, frame_info);
  operations_draw_block_inspection_panel (destination, inspect_this_pane,
                                          &state->inspected_block,
                                          state->block_change,
                                          state->changed_block_count,
                                          frame_info->frame_number);
}

void
operations_render_paused (PlatformState *p, RendererPlex *renderer)
{
  ZoomRect cur;
  RendererPlex split_source;
  s32 video_height;

  if (!clean_frame_buffer || !renderer || !p || !needs_paused_redraw)
    return;

  cur = get_current_zoom (
      split_screen_is_enabled () ? split_screen_get_selected_pane () : 0);
  memcpy (overlay_frame_buffer, clean_frame_buffer,
          (u64)renderer->w * renderer->h * sizeof (u32));
  video_height = block_inspection_open && !split_screen_is_enabled ()
                     ? MAX (1, renderer->h * 3 / 4)
                     : renderer->h;
  scale_image_region (overlay_frame_buffer, renderer->w, renderer->h, cur.x,
                      cur.y, cur.w, cur.h, renderer->image_buffer, renderer->w,
                      video_height, NULL);
  if (show_data_overlay[split_screen_is_enabled ()
                            ? split_screen_get_selected_pane ()
                            : 0])
    renderer_draw_motion_vectors (
        current_motion_vectors, current_motion_vector_count, renderer, NULL,
        temporal_coherence_enabled, cur.x, cur.y, cur.w, cur.h, video_height);
  operations_draw_inspected_blocks (
      renderer, block_inspection_open, inspected_blocks, inspected_block_count,
      inspected_block_change != OPERATIONS_BLOCK_CHANGE_NONE, cur.x, cur.y,
      cur.w, cur.h, video_height);
  draw_frame_info (renderer, &current_frame_info);
  if (split_screen_is_enabled ())
    {
      memcpy (overlay_frame_buffer, renderer->image_buffer,
              (u64)renderer->w * renderer->h * sizeof (u32));
      split_source
          = (RendererPlex){ renderer->w, renderer->h, overlay_frame_buffer };
      split_screen_compose_pane (renderer, &split_source, 0);
      split_screen_compose_pane (renderer, &split_source, 1);
    }

  if (!split_screen_is_enabled ())
    operations_draw_block_inspection_panel (renderer, block_inspection_open,
                                            &inspected_block,
                                            inspected_block_change,
                                            inspected_changed_block_count,
                                            current_frame_info.frame_number);

  platform_present (p);
  needs_paused_redraw = false;
}

bool
operations_take_paused_redraw_request (void)
{
  bool requested;

  requested = needs_paused_redraw;
  needs_paused_redraw = false;

  return requested;
}

// These modules share file-local state and helpers in one translation unit
#include "commands.c"
#include "split_screen.c"
#include "timeline.c"
#include "zoom.c"
