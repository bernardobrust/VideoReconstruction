#pragma once

#include "platform.h"
#include "renderer.h"
#include "renderer_pool.h"

bool commands_process_input (PlatformState *platform_state, s64 frame_count);
bool commands_is_open (void);
bool commands_take_redraw_request (void);
bool commands_take_restore_request (void);
bool commands_take_restart_request (void);
bool commands_take_split_toggle_request (void);
bool commands_take_frame_jump_request (s64 *frame_number);
void commands_draw (RendererPlex *renderer, RendererPool *pool);
