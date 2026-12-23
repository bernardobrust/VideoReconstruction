#pragma once

#include <libavutil/motion_vector.h>

#include "platform.h"
#include "renderer.h"
#include "renderer_pool.h"

// Tune how vector magnitude, arrow size, and overlay opacity appear
#define RENDERER_MV_MAX_MAGNITUDE 90.0f
#define RENDERER_MV_DISPLAY_LENGTH_DIVISOR 48.0f
#define RENDERER_MV_ARROW_THICKNESS 2
#define RENDERER_MV_ARROW_MARGIN 4
#define RENDERER_MV_ARROW_ALPHA 104u
#define RENDERER_MV_BLOCK_ALPHA 48u
#define RENDERER_MV_ZERO_BLOCK_COLOR 0x30FFFFFFu

// Set display dimensions used to scale motion-vector drawing density
void
renderer_motion_vectors_set_display_resolution (ScreenResolution resolution);
// Draw codec motion vectors over a frame, optionally using the row worker pool
void renderer_draw_motion_vectors (const AVMotionVector *motion_vectors,
                                   s32 count, RendererPlex *renderer,
                                   RendererPool *renderer_pool,
                                   bool temporal_coherence_enabled);
