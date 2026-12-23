#pragma once

#include <libavutil/motion_vector.h>

#include "platform.h"
#include "renderer.h"
#include "renderer_pool.h"

// Tune how vector magnitude, arrow size, and overlay opacity appear
#define RENDERER_MV_MAX_MAGNITUDE 90.0f
#define RENDERER_MV_DISPLAY_LENGTH_DIVISOR 48.0f
#define RENDERER_MV_ARROW_THICKNESS_DIVISOR 540
#define RENDERER_MV_ARROW_MARGIN 4
#define RENDERER_MV_ARROW_ALPHA 104u
#define RENDERER_MV_BLOCK_ALPHA 48u
#define RENDERER_MV_ZERO_BLOCK_COLOR 0x30FFFFFFu

// Draw codec vectors in the final viewport while mapping coordinates through
// the selected source crop
void renderer_draw_motion_vectors (const AVMotionVector *motion_vectors,
                                   s32 count, RendererPlex *renderer,
                                   RendererPool *renderer_pool,
                                   bool temporal_coherence_enabled, s32 crop_x,
                                   s32 crop_y, s32 crop_w, s32 crop_h,
                                   s32 view_h);
