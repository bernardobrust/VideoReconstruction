#include "motion_vectors.h"

#include "basic.h"
#include <assert.h>
#include <libavutil/motion_vector.h>
#include <math.h>
#include <stdio.h>

typedef struct
{
  const AVMotionVector *mvs;
  RendererPlex *frame_renderer;
  s32 count, crop_x, crop_y, crop_w, crop_h;
  f32 scale_x, scale_y, max_display_length;
  s32 thickness, arrow_margin;
  bool temporal_coherence_enabled;
} MotionVectorRenderContext;

// Each worker renders a disjoint set of rows, while iterating motion vectors
// in the same order. This preserves the sequential result where overlays meet
local void
process_motion_vector (const AVMotionVector *mv, RendererPlex *renderer,
                       s32 row_offset,
                       const MotionVectorRenderContext *context)
{
  s32 center_x, center_y, start_x, start_y, display_end_y, block_top,
      block_bottom;
  s32 arrow_min_y, arrow_max_y, end_x, end_y;
  f32 dx, dy, raw_len, normalized, motion_factor, display_len, scale;
  f32 source_dx, source_dy;
  u32 block_color, arrow_color;
  bool block_intersects, arrow_intersects;

  assert (context != NULL);

  center_x = (s32)(mv->w / 2);
  center_y = (s32)(mv->h / 2);
  start_x = (s32)roundf (((s32)mv->dst_x + center_x - context->crop_x)
                         * context->scale_x);
  start_y = (s32)roundf (((s32)mv->dst_y + center_y - context->crop_y)
                         * context->scale_y);
  source_dx = (f32)((s32)mv->src_x - (s32)mv->dst_x);
  source_dy = (f32)((s32)mv->src_y - (s32)mv->dst_y);
  dx = source_dx * context->scale_x;
  dy = source_dy * context->scale_y;
  if (context->temporal_coherence_enabled && mv->source < 0)
    {
      dx = -dx;
      dy = -dy;
    }
  display_end_y = start_y + (s32)dy;
  block_top
      = (s32)roundf (((s32)mv->dst_y - context->crop_y) * context->scale_y);
  block_bottom = (s32)roundf (((s32)mv->dst_y + (s32)mv->h - context->crop_y)
                              * context->scale_y)
                 - 1;

  // The arrow head and shaft extend only a few pixels beyond the vector line.
  // This conservative bound avoids repeating geometry work on other row
  // partitions while still allowing an arrow to cross a partition boundary
  arrow_min_y = MIN (start_y, display_end_y) - context->arrow_margin;
  arrow_max_y = MAX (start_y, display_end_y) + context->arrow_margin;
  block_intersects
      = block_top < row_offset + renderer->h && block_bottom >= row_offset;
  arrow_intersects
      = arrow_max_y >= row_offset && arrow_min_y < row_offset + renderer->h;
  if (!block_intersects && !arrow_intersects)
    return;

  start_y -= row_offset;
  raw_len = hypot_f32 (source_dx, source_dy);
  normalized = clamp_f32 (raw_len / RENDERER_MV_MAX_MAGNITUDE, 0.0f, 1.0f);
  motion_factor = sqrtf (normalized);
  arrow_color = interpolate_color_br (motion_factor);
  arrow_color = (arrow_color & 0x00FFFFFF) | (RENDERER_MV_ARROW_ALPHA << 24);
  block_color = raw_len == 0.0f ? RENDERER_MV_ZERO_BLOCK_COLOR
                                : (arrow_color & 0x00FFFFFF)
                                      | (RENDERER_MV_BLOCK_ALPHA << 24);

  if (block_intersects)
    {
      s32 block_x, block_y, block_right;

      block_x = (s32)roundf (((s32)mv->dst_x - context->crop_x)
                             * context->scale_x);
      block_y = block_top - row_offset;
      block_right
          = (s32)roundf (((s32)mv->dst_x + (s32)mv->w - context->crop_x)
                         * context->scale_x)
            - 1;
      draw_rectangle_t (block_x, block_y, block_right,
                        block_bottom - row_offset, block_color, renderer);
    }

  if (raw_len == 0.0f)
    return;

  display_len = MIN (hypot_f32 (dx, dy), context->max_display_length);
  scale = display_len / hypot_f32 (dx, dy);
  end_x = start_x + (s32)roundf (dx * scale);
  end_y = start_y + (s32)roundf (dy * scale);
  draw_arrow_t (start_x, start_y, end_x, end_y, context->thickness,
                arrow_color, renderer);
}

local void
process_motion_vector_rows (void *arg, s32 first_row, s32 end_row)
{
  MotionVectorRenderContext *context;
  RendererPlex row_renderer;
  s32 i;

  context = arg;
  assert (context != NULL && first_row >= 0
          && end_row <= context->frame_renderer->h);

  if (first_row >= end_row)
    return;

  row_renderer.w = context->frame_renderer->w;
  row_renderer.h = end_row - first_row;
  row_renderer.image_buffer
      = context->frame_renderer->image_buffer + first_row * row_renderer.w;

  for (i = 0; i < context->count; ++i)
    process_motion_vector (&context->mvs[i], &row_renderer, first_row,
                           context);
}

void
renderer_draw_motion_vectors (const AVMotionVector *motion_vectors, s32 count,
                              RendererPlex *renderer,
                              RendererPool *renderer_pool,
                              bool temporal_coherence_enabled, s32 crop_x,
                              s32 crop_y, s32 crop_w, s32 crop_h, s32 view_h)
{
  MotionVectorRenderContext context;
  s32 display_size;

  assert (motion_vectors != NULL || count == 0);
  assert (renderer != NULL && count >= 0 && crop_x >= 0 && crop_y >= 0
          && crop_w > 0 && crop_h > 0 && view_h > 0 && view_h <= renderer->h);
  context.mvs = motion_vectors;
  context.frame_renderer = renderer;
  context.count = count;
  context.crop_x = crop_x;
  context.crop_y = crop_y;
  context.crop_w = crop_w;
  context.crop_h = crop_h;
  context.scale_x = (f32)renderer->w / crop_w;
  context.scale_y = (f32)view_h / crop_h;
  display_size = MIN (renderer->w, view_h);
  context.max_display_length
      = (f32)display_size / RENDERER_MV_DISPLAY_LENGTH_DIVISOR;
  context.thickness
      = MAX (1, display_size / RENDERER_MV_ARROW_THICKNESS_DIVISOR);
  context.arrow_margin = context.thickness + RENDERER_MV_ARROW_MARGIN;
  context.temporal_coherence_enabled = temporal_coherence_enabled;

  if (count > 0)
    {
      if (renderer_pool != NULL)
        renderer_pool_run_rows (renderer_pool, view_h,
                                process_motion_vector_rows, &context);
      else
        process_motion_vector_rows (&context, 0, view_h);
    }
}
