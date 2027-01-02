typedef struct
{
  u32 *src, *dst;
  s32 src_w, src_h, dst_w, dst_h, zx, zy, zw, zh;
  s32 *x_map;
  bool fast_copy;
} ScaleRowsContext;

// Scale an assigned row range for parallel processing by the renderer pool
local void
scale_image_rows (void *arg, s32 first_row, s32 end_row)
{
  ScaleRowsContext *context;
  u32 *src_row, *dst_row;
  s32 x, y, sy;

  context = arg;
  for (y = first_row; y < end_row; ++y)
    {
      src_row = context->src;
      dst_row = context->dst + (u64)y * context->dst_w;

      if (context->fast_copy)
        {
          memcpy (dst_row, src_row + (u64)y * context->src_w,
                  (u64)context->dst_w * sizeof (*dst_row));
          continue;
        }

      sy = context->zy + (s32)(((s64)y * context->zh) / context->dst_h);
      if (sy >= context->src_h)
        sy = context->src_h - 1;

      src_row += (u64)sy * context->src_w;

      for (x = 0; x < context->dst_w; ++x)
        dst_row[x] = src_row[context->x_map[x]];
    }
}

local void
scale_image_region (u32 *src, s32 src_w, s32 src_h, s32 zx, s32 zy, s32 zw,
                    s32 zh, u32 *dst, s32 dst_w, s32 dst_h, RendererPool *pool)
{
  bool fast_copy;
  s32 x, sx;
  ScaleRowsContext context;

  fast_copy = zx == 0 && zy == 0 && zw == dst_w && zh == dst_h
              && src_w == dst_w && src_h == dst_h;

  // Keep the crop within the source image before building the horizontal map
  if (zx < 0)
    zx = 0;
  if (zy < 0)
    zy = 0;
  if (zw < 1)
    zw = 1;
  if (zh < 1)
    zh = 1;
  if (zx + zw > src_w)
    zw = src_w - zx;
  if (zy + zh > src_h)
    zh = src_h - zy;

  if (likely (!fast_copy))
    {
      for (x = 0; x < dst_w; ++x)
        {
          sx = zx + (s32)(((s64)x * zw) / dst_w);
          if (sx >= src_w)
            sx = src_w - 1;
          scale_x_map[x] = sx;
        }
    }

  context
      = (ScaleRowsContext){ src, dst, src_w, src_h, dst_w,       dst_h,
                            zx,  zy,  zw,    zh,    scale_x_map, fast_copy };
  if (pool != NULL)
    renderer_pool_run_rows (pool, dst_h, scale_image_rows, &context);
  else
    scale_image_rows (&context, 0, dst_h);
}

local void
zoom_match_pane (s32 source, s32 target)
{
  assert (source >= 0 && source < 2 && target >= 0 && target < 2);

  zoom_stack[target].len = zoom_stack[source].len;
  memcpy (zoom_stack[target].items, zoom_stack[source].items,
          (u64)zoom_stack[source].len * sizeof (*zoom_stack[source].items));
}

local void
zoom_close_block_inspector (void)
{
  if (!block_inspection_open)
    return;

  block_inspection_open = false;
  inspection_pane = 0;
  inspected_block_tracking = false;
  inspected_block_count = 0;
  inspected_block_change = OPERATIONS_BLOCK_CHANGE_NONE;
  inspected_changed_block_count = 0;
  needs_paused_redraw = true;
}

local bool
zoom_select_block (InspectorPlayback *playback, s32 pane, s32 mouse_x,
                   s32 mouse_y)
{
  ZoomRect zoom, base_zoom;
  FrameQueueFrame frame = { 0 };
  const AVMotionVector *mv;
  const AVMotionVector *motion_vectors;
  const FrameQueueBlockRect *blocks;
  AVMotionVector selected_block;
  u64 area, smallest_area;
  s64 source_x, source_y, center_x, center_y, selected_frame_number;
  s32 i, selected, zoom_w, zoom_h, max_x, max_y, video_height, pane_x, pane_w,
      motion_vector_count;
  bool was_open, same_inspection_pane, frame_acquired,
      selected_from_motion_vectors;

  if (current_renderer == NULL || playback == NULL || pane < 0 || pane > 1)
    return false;

  was_open = block_inspection_open;
  same_inspection_pane = was_open && pane == inspection_pane;
  if (!split_screen_is_enabled ())
    pane = 0;

  pane_x
      = split_screen_is_enabled () && pane == 1 ? current_renderer->w / 2 : 0;
  pane_w = split_screen_is_enabled ()
               ? (pane == 0 ? current_renderer->w / 2
                            : current_renderer->w - pane_x)
               : current_renderer->w;
  if (pane_w <= 0 || mouse_x < pane_x || mouse_x >= pane_x + pane_w
      || mouse_y < 0 || mouse_y >= current_renderer->h
      || data_view[pane] == INSPECTOR_DATA_COLOR)
    return false;

  video_height = was_open && pane == inspection_pane
                     ? MAX (1, current_renderer->h * 3 / 4)
                     : current_renderer->h;
  if (mouse_y >= video_height)
    return false;

  zoom = get_current_zoom (pane);
  source_x = zoom.x + ((s64)(mouse_x - pane_x) * zoom.w) / pane_w;
  source_y = zoom.y + ((s64)mouse_y * zoom.h) / video_height;

  frame_acquired = false;
  selected_frame_number = current_frame_info.frame_number;
  if (split_screen_is_enabled ())
    {
      s64 frame_number = split_screen_get_frame_number (pane);

      if (frame_number < 0
          || frame_queue_history_find (&playback->decoded_frames, frame_number,
                                       &frame)
                 != 0)
        return false;

      frame_acquired = true;
      selected_frame_number = frame_number;
      motion_vectors = frame.motion_vectors;
      motion_vector_count = frame.motion_vector_count;
      blocks = frame.blocks;
    }
  else
    {
      motion_vectors = current_motion_vectors;
      motion_vector_count = current_motion_vector_count;
      blocks = current_compression_blocks;
    }

  selected = -1;
  selected_from_motion_vectors = true;
  smallest_area = UINT64_MAX;

  for (i = 0; i < motion_vector_count; ++i)
    {
      mv = &motion_vectors[i];
      if (mv->w <= 0 || mv->h <= 0 || source_x < mv->dst_x
          || source_x >= (s64)mv->dst_x + mv->w || source_y < mv->dst_y
          || source_y >= (s64)mv->dst_y + mv->h)
        continue;

      area = (u64)mv->w * (u64)mv->h;
      if (area < smallest_area)
        {
          selected = i;
          smallest_area = area;
        }
    }

  if (selected < 0 && data_view[pane] == INSPECTOR_DATA_INTRA_PREDICTION)
    {
      selected_from_motion_vectors = false;
      for (i = 0; i < (frame_acquired ? frame.block_count
                                      : current_compression_block_count);
           ++i)
        {
          if ((blocks[i].flags & DAV1D_COMPRESSION_BLOCK_INTRA) == 0
              || source_x < blocks[i].x
              || source_x >= (s64)blocks[i].x + blocks[i].w
              || source_y < blocks[i].y
              || source_y >= (s64)blocks[i].y + blocks[i].h)
            continue;

          area = (u64)blocks[i].w * blocks[i].h;
          if (area < smallest_area)
            {
              selected = i;
              smallest_area = area;
            }
        }
    }

  if (selected < 0)
    {
      if (frame_acquired)
        frame_queue_history_release (&playback->decoded_frames, frame);

      return false;
    }

  assert (zoom_stack[pane].len > 0);
  if (selected_from_motion_vectors)
    selected_block = motion_vectors[selected];
  else
    {
      selected_block = (AVMotionVector){ 0 };
      selected_block.dst_x = (s16)blocks[selected].x;
      selected_block.dst_y = (s16)blocks[selected].y;
      selected_block.src_x = selected_block.dst_x;
      selected_block.src_y = selected_block.dst_y;
      selected_block.w = (u8)blocks[selected].w;
      selected_block.h = (u8)blocks[selected].h;
    }
  inspected_block = selected_block;
  if (frame_acquired)
    operations_select_inspected_block_details (frame.blocks, frame.block_count,
                                               frame.transforms,
                                               frame.transform_count);
  else
    operations_select_inspected_block_details (
        current_compression_blocks, current_compression_block_count,
        current_transforms, current_transform_count);
  if (frame_acquired)
    frame_queue_history_release (&playback->decoded_frames, frame);

  base_zoom = zoom;
  if (!was_open || pane != inspection_pane)
    inspection_pane = pane;
  tracked_block = selected_block;
  tracked_frame_number = selected_frame_number;
  inspected_block_tracking = selected_from_motion_vectors;
  inspected_blocks[0]
      = (OperationsBlockRect){ selected_block.dst_x, selected_block.dst_y,
                               selected_block.w, selected_block.h };
  inspected_block_count = 1;
  inspected_block_change = OPERATIONS_BLOCK_CHANGE_NONE;
  inspected_changed_block_count = 0;
  zoom_w = same_inspection_pane ? base_zoom.w
                                : MAX (1, (s32)((s64)base_zoom.w * 4 / 5));
  zoom_h = same_inspection_pane ? base_zoom.h
                                : MAX (1, (s32)((s64)base_zoom.h * 4 / 5));
  center_x = (s64)inspected_block.dst_x + inspected_block.w / 2;
  center_y = (s64)inspected_block.dst_y + inspected_block.h / 2;
  max_x = current_renderer->w - zoom_w;
  max_y = current_renderer->h - zoom_h;
  zoom = base_zoom;
  zoom.x = clamp_s32 ((s32)(center_x - zoom_w / 2), 0, max_x);
  zoom.y = clamp_s32 ((s32)(center_y - zoom_h / 2), 0, max_y);
  zoom.w = zoom_w;
  zoom.h = zoom_h;
  zoom_stack[pane].items[zoom_stack[pane].len - 1] = zoom;
  block_inspection_open = true;
  if (!was_open)
    timeline_pause ();
  needs_paused_redraw = true;

  return true;
}

local void
zoom_apply_wheel (s32 pane, s32 mouse_x, s32 mouse_y, s32 delta)
{
  s32 pane_x, pane_w, video_height, local_x, first_pane, pane_count;
  s32 step, action_pane, new_w, new_h, new_x, new_y, max_x, max_y;
  s64 anchor_x, anchor_y;
  ZoomRect current, next;

  pane_x
      = split_screen_is_enabled () && pane == 1 ? current_renderer->w / 2 : 0;
  pane_w = split_screen_is_enabled ()
               ? (pane == 0 ? current_renderer->w / 2
                            : current_renderer->w - pane_x)
               : current_renderer->w;
  video_height = block_inspection_open && pane == inspection_pane
                     ? MAX (1, current_renderer->h * 3 / 4)
                     : current_renderer->h;
  local_x = mouse_x - pane_x;

  if (pane_w <= 0 || local_x < 0 || local_x >= pane_w || mouse_y < 0
      || mouse_y >= video_height)
    return;

  delta = clamp_s32 (delta, -8, 8);
  first_pane = split_screen_is_mirrored () ? 0 : pane;
  pane_count = split_screen_is_mirrored () ? 2 : 1;

  for (step = 0; step < abs (delta); ++step)
    for (action_pane = first_pane; action_pane < first_pane + pane_count;
         ++action_pane)
      {
        current = get_current_zoom (action_pane);
        anchor_x = current.x + ((s64)local_x * current.w) / pane_w;
        anchor_y = current.y + ((s64)mouse_y * current.h) / video_height;
        if (delta > 0)
          {
            new_w = MAX (1, current.w * 5 / 6);
            new_h = MAX (1, current.h * 5 / 6);
          }
        else
          {
            new_w
                = (s32)MIN ((s64)current_renderer->w, (s64)current.w * 6 / 5);
            new_h
                = (s32)MIN ((s64)current_renderer->h, (s64)current.h * 6 / 5);
          }

        if (new_w == current.w && new_h == current.h)
          continue;

        new_x = (s32)(anchor_x - ((s64)local_x * new_w) / pane_w);
        new_y = (s32)(anchor_y - ((s64)mouse_y * new_h) / video_height);
        max_x = current_renderer->w - new_w;
        max_y = current_renderer->h - new_h;
        next = (ZoomRect){ clamp_s32 (new_x, 0, max_x),
                           clamp_s32 (new_y, 0, max_y), new_w, new_h };
        push_zoom (next, action_pane);
      }

  needs_paused_redraw = true;
}

local void
zoom_process_input (InspectorPlayback *playback)
{
  s32 mx, my, pane, pane_x, pane_w, scale, margin, panel_top, close_left,
      close_top, video_height, wheel_delta, action_pane, wheel_pane;
  s32 source_delta_x, source_delta_y, max_x, max_y;
  bool right_pressed, right_just_pressed, right_just_released;
  ZoomRect current, next;

  input_get_mouse_pos (&mx, &my);
  wheel_delta = input_take_mouse_wheel_delta ();
  pane = split_screen_is_enabled () ? split_screen_get_selected_pane () : 0;
  pane_x
      = split_screen_is_enabled () && pane == 1 ? current_renderer->w / 2 : 0;
  pane_w = split_screen_is_enabled ()
               ? (pane == 0 ? current_renderer->w / 2
                            : current_renderer->w - pane_x)
               : current_renderer->w;

  if (block_inspection_open && !split_screen_is_enabled ()
      && inspection_pane != 0)
    zoom_close_block_inspector ();

  if (block_inspection_open && pane == inspection_pane)
    {
      scale = inspector_ui_scale (current_renderer);
      margin = inspector_ui_measure (current_renderer, 8);
      panel_top = current_renderer->h * 3 / 4;
      video_height = MAX (1, panel_top);
      close_left = pane_w
                   - (margin * 3 + RENDERER_FONT_5X7_WIDTH * scale) * pane_w
                         / current_renderer->w;
      close_top = panel_top + margin + 7 * scale;

      if (my >= panel_top && mx >= pane_x + close_left && mx < pane_x + pane_w
          && my < close_top)
        {
          if (input_is_mouse_button_just_pressed (MOUSE_LEFT))
            {
              zoom_close_block_inspector ();
              return;
            }
        }

      if (my >= video_height
          && (input_was_mouse_button_just_pressed (MOUSE_LEFT)
              || input_was_mouse_button_just_pressed (MOUSE_RIGHT)))
        return;
    }

  if (input_is_mouse_button_just_pressed (MOUSE_LEFT)
      && zoom_select_block (playback, pane, mx, my))
    return;

  right_pressed = input_is_mouse_button_pressed (MOUSE_RIGHT);
  right_just_pressed = input_is_mouse_button_just_pressed (MOUSE_RIGHT);
  right_just_released = input_is_mouse_button_just_released (MOUSE_RIGHT);
  video_height = block_inspection_open && pane == inspection_pane
                     ? MAX (1, current_renderer->h * 3 / 4)
                     : current_renderer->h;
  if (right_just_pressed && my >= video_height)
    is_panning = false;
  else if (right_just_pressed)
    {
      is_panning = true;
      pan_start_x = mx;
      pan_start_y = my;
      pan_start_zoom[0] = get_current_zoom (0);
      pan_start_zoom[1] = get_current_zoom (1);
    }

  if (is_panning && (right_pressed || right_just_released))
    for (action_pane = split_screen_is_mirrored () ? 0 : pane;
         action_pane < (split_screen_is_mirrored () ? 2 : pane + 1);
         ++action_pane)
      {
        current = pan_start_zoom[action_pane];
        source_delta_x = (s32)((((s64)mx - pan_start_x) * current.w) / pane_w);
        source_delta_y
            = (s32)(((s64)(my - pan_start_y) * current.h) / video_height);
        max_x = current_renderer->w - current.w;
        max_y = current_renderer->h - current.h;
        next = current;
        next.x = clamp_s32 (current.x - source_delta_x, 0, max_x);
        next.y = clamp_s32 (current.y - source_delta_y, 0, max_y);
        if (next.x != get_current_zoom (action_pane).x
            || next.y != get_current_zoom (action_pane).y)
          {
            zoom_stack[action_pane].items[zoom_stack[action_pane].len - 1]
                = next;
            needs_paused_redraw = true;
          }
      }

  if (right_just_released)
    is_panning = false;

  if (wheel_delta != 0)
    {
      wheel_pane = split_screen_is_enabled () && mx >= current_renderer->w / 2
                       ? 1
                       : 0;
      zoom_apply_wheel (wheel_pane, mx, my, wheel_delta);
    }
}
