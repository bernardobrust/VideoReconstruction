#pragma once

#include "arena.h"
#include "frame_queue.h"
#include "macros.h"
#include "platform.h"
#include "renderer.h"
#include "renderer_pool.h"
#include <libavutil/motion_vector.h>

extern f64 playback_speed;
extern bool paused;

typedef struct
{
  s64 frame_number, pts;
  s32 width, height;
  f64 frame_rate;
} FrameInfo;

enum
{
  OPERATIONS_MAX_INSPECTED_BLOCKS = 256,
  OPERATIONS_BLOCK_CHANGE_NONE,
  OPERATIONS_BLOCK_CHANGE_SPLIT,
  OPERATIONS_BLOCK_CHANGE_MERGE
};

typedef enum
{
  INSPECTOR_DATA_COLOR,
  INSPECTOR_DATA_MOTION_VECTORS,
  INSPECTOR_DATA_INTRA_PREDICTION,
  INSPECTOR_DATA_Y,
  INSPECTOR_DATA_U,
  INSPECTOR_DATA_V,
  INSPECTOR_DATA_VIEW_COUNT
} InspectorDataView;

typedef struct
{
  u8 flags, prediction_mode[2], partition, partition_level;
  s8 reference[2];
  s16 temporal_offset[2];
  u8 reference_slot[2], n_references;
  u8 transform_type, transform_plane;
  u16 transform_w, transform_h;
  bool has_compression_block, has_transform;
} OperationsBlockDetails;

typedef struct
{
  u16 x, y, w, h;
} OperationsBlockRect;

typedef struct
{
  // Source-image crop used by the render worker
  s32 zoom_x, zoom_y, zoom_w, zoom_h;
  bool temporal_coherence_enabled;
  bool block_inspection_open;
  bool inspected_block_tracking;
  InspectorDataView data_view;
  AVMotionVector inspected_block;
  OperationsBlockDetails inspected_block_details;
  OperationsBlockRect inspected_blocks[OPERATIONS_MAX_INSPECTED_BLOCKS];
  s32 inspected_block_count, block_change, changed_block_count;
  s32 pane, inspection_pane;
} OperationsRenderState;

typedef struct InspectorPlayback InspectorPlayback;

// Copy operation state under the inspector state lock before worker rendering
// so input can continue updating the live state during a frame.

// Return the arena capacity needed for operation buffers at the given size
u64 operations_memory_required (s32 w, s32 h);

// Initialize operation buffers and the base zoom level
void operations_init (RendererPlex *renderer, Arena *arena);
s32 inspector_ui_scale (const RendererPlex *renderer);
s32 inspector_ui_measure (const RendererPlex *renderer, s32 base_pixels);
void operations_set_fullscreen (bool enabled);
void operations_set_paused_frame_info (const FrameInfo *frame_info);
void operations_cycle_data_view (s32 pane);
const char *operations_data_view_name (InspectorDataView view);
void operations_select_inspected_block_details (
    const FrameQueueBlockRect *blocks, s32 block_count,
    const FrameQueueTransform *transforms, s32 transform_count);
void operations_get_block_details (const AVMotionVector *selected,
                                   const FrameQueueBlockRect *blocks,
                                   s32 block_count,
                                   const FrameQueueTransform *transforms,
                                   s32 transform_count,
                                   OperationsBlockDetails *details);

// Save a decoded frame and its motion vectors for rendering
void operations_on_frame_decoded (RendererPlex *renderer,
                                  const AVMotionVector *motion_vectors,
                                  s32 motion_vector_count,
                                  const FrameQueueBlockRect *blocks,
                                  s32 block_count,
                                  const FrameQueueTransform *transforms,
                                  s32 transform_count, s64 frame_number);
// Follow the selected block in a pane using the next frame's reference vectors
void operations_track_inspected_block (s32 pane, s64 frame_number,
                                       const AVMotionVector *motion_vectors,
                                       s32 motion_vector_count,
                                       const FrameQueueBlockRect *blocks,
                                       s32 block_count,
                                       const FrameQueueTransform *transforms,
                                       s32 transform_count);
// Copy mutable operation state while the caller holds the inspector state lock
void operations_get_render_state (OperationsRenderState *state, s32 pane);
// Render a frame using the captured crop and overlay settings
void operations_apply_zoom (RendererPlex *renderer, RendererPool *pool,
                            const OperationsRenderState *state,
                            const FrameInfo *frame_info);
void operations_render_frame (
    const RendererPlex *source, const AVMotionVector *motion_vectors,
    s32 motion_vector_count, const FrameQueueBlockRect *blocks,
    s32 block_count, RendererPlex *destination, RendererPool *pool,
    const OperationsRenderState *state, const FrameInfo *frame_info);
// Redraw and present the current frame when paused state changes
void operations_render_paused (PlatformState *platform_state,
                               RendererPlex *renderer);
bool operations_take_paused_redraw_request (void);

// Update zoom, overlay, playback, and timeline controls from current input
void process_input (PlatformState *platform_state,
                    InspectorPlayback *playback);
// Update the timeline from input and report whether its state changed
bool timeline_process_input (bool allow_frame_step);
// Pause playback without clearing queued frame-step requests
void timeline_pause (void);
// Consume and clear accumulated frame-step requests
s32 timeline_take_frame_step_request (void);
