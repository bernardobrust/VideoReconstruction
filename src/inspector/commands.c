#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "colors.h"
#include "commands.h"
#include "input.h"
#include "operations.h"
#include "split_screen.h"

enum
{
  COMMAND_RESTART,
  COMMAND_PLAY_PAUSE,
  COMMAND_SPLIT_SCREEN,
  COMMAND_MIRROR_PANES,
  COMMAND_ALIGN_PANES,
  COMMAND_DATA_VIEW,
  COMMAND_TEMPORAL_COHERENCE,
  COMMAND_FULLSCREEN,
  COMMAND_SPEED_UP,
  COMMAND_SLOW_DOWN,
  COMMAND_JUMP_TO_FRAME,
  COMMAND_COUNT,
  COMMAND_ROW_PADDING = 10,
  COMMAND_PANEL_MARGIN = 16,
  COMMAND_FRAME_INPUT_CAPACITY = 10
};

global const char *const command_names[COMMAND_COUNT] = {
  "RESTART (R)",
  "PLAY/PAUSE (SPACE)",
  "SPLIT SCREEN (S)",
  "MIRROR PANES (M)",
  "ALIGN PANES (A)",
  "DATA VIEW (T)",
  "TEMPORAL COHERENCE (OFF)",
  "FULLSCREEN (F)",
  "SPEED UP (UP)",
  "SLOW DOWN (DOWN)",
  "JUMP TO FRAME",
};

enum
{
  FRAME_INPUT_ERROR_NONE,
  FRAME_INPUT_ERROR_EMPTY,
  FRAME_INPUT_ERROR_TOO_LARGE,
  FRAME_INPUT_ERROR_OUTSIDE_VIDEO
};

global const KeyValue command_digit_keys[10] = {
  DIGIT_0, DIGIT_1, DIGIT_2, DIGIT_3, DIGIT_4,
  DIGIT_5, DIGIT_6, DIGIT_7, DIGIT_8, DIGIT_9,
};

global bool command_palette_open = false;
global bool command_palette_redraw = false;
global bool command_palette_restore = false;
global bool command_restart_requested = false;
global bool command_split_toggle_requested = false;
global bool command_frame_input_open = false;
global bool command_frame_jump_requested = false;
global char command_frame_input[COMMAND_FRAME_INPUT_CAPACITY + 1] = { 0 };
global s32 command_frame_input_length = 0;
global s32 command_frame_input_error = FRAME_INPUT_ERROR_NONE;
global s64 command_frame_jump_number = -1;
global s32 command_selected = 0;

typedef struct
{
  RendererPlex *renderer;
  s32 left, right, top, bottom, selected_top, selected_bottom;
  u32 background, highlight, border;
} CommandPaletteRows;

local void commands_draw_rows (void *arg, s32 first_row, s32 end_row);
local void commands_close (void);
local void commands_execute (PlatformState *platform_state, s32 command);
local bool commands_process_frame_input (bool *keys, s64 frame_count);
local const char *commands_frame_input_status (void);
local const char *commands_name (s32 command, char *buffer, u64 capacity);
local void commands_draw_text (RendererPlex *renderer, const char *text, s32 x,
                               s32 y, u32 color, s32 scale);

bool
commands_process_input (PlatformState *platform_state, s64 frame_count)
{
  assert (platform_state != NULL);

  if (command_palette_open)
    input_take_mouse_wheel_delta ();

  bool keys[KEY_VALUE_COUNT];
  bool up_pressed, down_pressed;
  s32 key;

  if (!command_palette_open)
    {
      if (!input_is_key_just_pressed (P) || !input_is_key_pressed (CTRL))
        return false;

      command_palette_open = true;
      command_selected = 0;
      command_palette_redraw = true;
      input_take_mouse_wheel_delta ();
      timeline_pause ();
      needs_paused_redraw = true;

      return true;
    }

  for (key = 0; key < KEY_VALUE_COUNT; ++key)
    keys[key] = input_is_key_just_pressed ((KeyValue)key);

  if (keys[P] && input_is_key_pressed (CTRL))
    {
      commands_close ();

      return true;
    }

  if (keys[ESC])
    {
      commands_close ();

      return true;
    }

  if (command_frame_input_open)
    return commands_process_frame_input (keys, frame_count);

  up_pressed = keys[UP] || keys[LEFT];
  down_pressed = keys[DOWN] || keys[RIGHT];
  if (up_pressed != down_pressed)
    {
      command_selected
          = (command_selected + COMMAND_COUNT + (up_pressed ? -1 : 1))
            % COMMAND_COUNT;
      command_palette_redraw = true;
    }

  if (keys[ENTER])
    {
      commands_execute (platform_state, command_selected);
      if (!command_frame_input_open)
        commands_close ();
    }

  return true;
}

bool
commands_is_open (void)
{
  return command_palette_open;
}

bool
commands_take_redraw_request (void)
{
  bool requested;

  requested = command_palette_redraw;
  command_palette_redraw = false;

  return requested;
}

bool
commands_take_restore_request (void)
{
  bool requested;

  requested = command_palette_restore;
  command_palette_restore = false;

  return requested;
}

bool
commands_take_restart_request (void)
{
  bool requested;

  requested = command_restart_requested;
  command_restart_requested = false;

  return requested;
}

bool
commands_take_split_toggle_request (void)
{
  bool requested;

  requested = command_split_toggle_requested;
  command_split_toggle_requested = false;

  return requested;
}

bool
commands_take_frame_jump_request (s64 *frame_number)
{
  assert (frame_number != NULL);

  bool requested;

  requested = command_frame_jump_requested;
  if (requested)
    {
      *frame_number = command_frame_jump_number;
      command_frame_jump_requested = false;
    }

  return requested;
}

local bool
commands_process_frame_input (bool *keys, s64 frame_count)
{
  s32 digit;
  s64 frame_number;
  bool changed;

  assert (keys != NULL);

  changed = false;
  for (digit = 0; digit < 10; ++digit)
    if (keys[command_digit_keys[digit]])
      {
        if (command_frame_input_length < COMMAND_FRAME_INPUT_CAPACITY)
          {
            command_frame_input[command_frame_input_length++]
                = (char)('0' + digit);
            command_frame_input[command_frame_input_length] = '\0';
            command_frame_input_error = FRAME_INPUT_ERROR_NONE;
          }
        else
          command_frame_input_error = FRAME_INPUT_ERROR_TOO_LARGE;

        changed = true;
      }

  if (keys[BACKSPACE])
    {
      if (command_frame_input_length > 0)
        command_frame_input[--command_frame_input_length] = '\0';
      command_frame_input_error = FRAME_INPUT_ERROR_NONE;
      changed = true;
    }

  if (keys[ENTER])
    {
      if (command_frame_input_length == 0)
        command_frame_input_error = FRAME_INPUT_ERROR_EMPTY;
      else
        {
          frame_number = 0;
          for (digit = 0; digit < command_frame_input_length; ++digit)
            {
              s32 value = command_frame_input[digit] - '0';

              if (frame_number > (INT32_MAX - value) / 10)
                {
                  command_frame_input_error = FRAME_INPUT_ERROR_TOO_LARGE;
                  break;
                }

              frame_number = frame_number * 10 + value;
            }

          if (command_frame_input_error == FRAME_INPUT_ERROR_NONE
              && frame_count > 0 && frame_number >= frame_count)
            command_frame_input_error = FRAME_INPUT_ERROR_OUTSIDE_VIDEO;

          if (command_frame_input_error == FRAME_INPUT_ERROR_NONE)
            {
              command_frame_jump_number = frame_number;
              command_frame_jump_requested = true;
              commands_close ();

              return true;
            }
        }

      changed = true;
    }

  if (changed)
    command_palette_redraw = true;

  return true;
}

local const char *
commands_frame_input_status (void)
{
  switch (command_frame_input_error)
    {
    case FRAME_INPUT_ERROR_EMPTY:
      return "ENTER A FRAME NUMBER";
    case FRAME_INPUT_ERROR_TOO_LARGE:
      return "FRAME NUMBER TOO LARGE";
    case FRAME_INPUT_ERROR_OUTSIDE_VIDEO:
      return "FRAME OUTSIDE VIDEO";
    default:
      return "ENTER JUMP ESC CANCEL";
    }
}

void
commands_draw (RendererPlex *renderer, RendererPool *pool)
{
  CommandPaletteRows rows;
  const char *title;
  const char *input_status;
  char frame_text[48];
  s32 scale, max_text_width, panel_width, panel_height, panel_left, panel_top,
      font_height, row_height, title_height, row_top, text_width, margin,
      padding, i, row_count;
  u32 text_color;

  assert (renderer != NULL && pool != NULL && command_palette_open);

  scale = inspector_ui_scale (renderer);
  title = command_frame_input_open ? "JUMP TO FRAME"
                                   : "COMMAND PALETTE (CTRL+P)";
  input_status = commands_frame_input_status ();
  snprintf (frame_text, sizeof (frame_text), "FRAME NUMBER: %s",
            command_frame_input);
  margin = inspector_ui_measure (renderer, COMMAND_PANEL_MARGIN);
  padding = inspector_ui_measure (renderer, COMMAND_ROW_PADDING);
  font_height = RENDERER_FONT_5X7_HEIGHT * scale;
  row_height = font_height + padding;
  title_height = font_height + inspector_ui_measure (renderer, 10);
  max_text_width = (s32)strlen (title);
  if (command_frame_input_open)
    {
      max_text_width = MAX (max_text_width, (s32)strlen (frame_text));
      max_text_width = MAX (max_text_width, (s32)strlen (input_status));
      row_count = 2;
    }
  else
    {
      for (i = 0; i < COMMAND_COUNT; ++i)
        {
          char command_text[64];

          commands_name (i, command_text, sizeof (command_text));
          max_text_width = MAX (max_text_width, (s32)strlen (command_text));
        }
      row_count = COMMAND_COUNT;
    }
  max_text_width *= RENDERER_FONT_5X7_ADVANCE * scale;
  panel_width = MIN (renderer->w, max_text_width + 2 * margin);
  panel_height = inspector_ui_measure (renderer, 16) + title_height
                 + inspector_ui_measure (renderer, 8) + row_count * row_height
                 + inspector_ui_measure (renderer, 12);
  panel_height = MIN (renderer->h, panel_height);
  panel_left = (renderer->w - panel_width) / 2;
  panel_top = (renderer->h - panel_height) / 2;
  row_top = panel_top + inspector_ui_measure (renderer, 16) + title_height
            + inspector_ui_measure (renderer, 8);

  rows = (CommandPaletteRows){
    renderer,
    panel_left,
    panel_left + panel_width - 1,
    panel_top,
    panel_top + panel_height - 1,
    command_frame_input_open ? row_top
                             : row_top + command_selected * row_height,
    command_frame_input_open
        ? row_top + row_height - 1
        : row_top + (command_selected + 1) * row_height - 1,
    INSPECTOR_COLOR_PANEL_BACKGROUND,
    INSPECTOR_COLOR_PALETTE_HIGHLIGHT,
    INSPECTOR_COLOR_PANEL_BORDER,
  };
  renderer_pool_run_rows (pool, renderer->h, commands_draw_rows, &rows);

  text_width = (s32)strlen (title) * RENDERER_FONT_5X7_ADVANCE * scale;
  commands_draw_text (renderer, title,
                      panel_left + (panel_width - text_width) / 2,
                      panel_top + inspector_ui_measure (renderer, 8),
                      INSPECTOR_COLOR_WHITE, scale);

  if (command_frame_input_open)
    {
      commands_draw_text (renderer, frame_text, panel_left + margin,
                          row_top + (row_height - font_height) / 2,
                          INSPECTOR_COLOR_WHITE, scale);
      text_width
          = (s32)strlen (input_status) * RENDERER_FONT_5X7_ADVANCE * scale;
      text_color = command_frame_input_error == FRAME_INPUT_ERROR_NONE
                       ? INSPECTOR_COLOR_MUTED_TEXT
                       : INSPECTOR_COLOR_ERROR;
      commands_draw_text (
          renderer, input_status, panel_left + (panel_width - text_width) / 2,
          row_top + row_height + (row_height - font_height) / 2, text_color,
          scale);

      return;
    }

  for (i = 0; i < COMMAND_COUNT; ++i)
    {
      char command_text[64];

      commands_name (i, command_text, sizeof (command_text));
      text_width
          = (s32)strlen (command_text) * RENDERER_FONT_5X7_ADVANCE * scale;
      text_color = i == command_selected ? INSPECTOR_COLOR_WHITE
                                         : INSPECTOR_COLOR_MUTED_TEXT;
      commands_draw_text (
          renderer, command_text, panel_left + (panel_width - text_width) / 2,
          row_top + i * row_height + (row_height - font_height) / 2,
          text_color, scale);
    }
}

local void
commands_draw_rows (void *arg, s32 first_row, s32 end_row)
{
  CommandPaletteRows *rows = arg;
  u32 color;
  s32 x, y;

  for (y = MAX (first_row, rows->top); y < MIN (end_row, rows->bottom + 1);
       ++y)
    for (x = rows->left; x <= rows->right; ++x)
      {
        if (x == rows->left || x == rows->right || y == rows->top
            || y == rows->bottom)
          color = rows->border;
        else if (y >= rows->selected_top && y <= rows->selected_bottom)
          color = rows->highlight;
        else
          color = rows->background;

        rows->renderer->image_buffer[(u64)y * rows->renderer->w + x] = color;
      }
}

local void
commands_close (void)
{
  command_palette_open = false;
  command_frame_input_open = false;
  command_palette_redraw = false;
  needs_paused_redraw = true;

  if (split_screen_is_enabled ())
    {
      command_palette_restore = !command_split_toggle_requested;
      if (command_palette_restore)
        split_screen_request_all ();
    }
}

local void
commands_execute (PlatformState *platform_state, s32 command)
{
  assert (platform_state != NULL && command >= 0 && command < COMMAND_COUNT);

  s32 pane;

  switch (command)
    {
    case COMMAND_RESTART:
      command_restart_requested = true;
      break;
    case COMMAND_PLAY_PAUSE:
      paused = !paused;
      break;
    case COMMAND_SPLIT_SCREEN:
      command_split_toggle_requested = true;
      break;
    case COMMAND_MIRROR_PANES:
      split_screen_toggle_mirror ();
      break;
    case COMMAND_ALIGN_PANES:
      if (split_screen_is_enabled ())
        {
          pane = split_screen_get_selected_pane ();
          split_screen_adjust_panes ();
          zoom_match_pane (pane, 1 - pane);
          data_view[1 - pane] = data_view[pane];
        }
      break;
    case COMMAND_DATA_VIEW:
      pane
          = split_screen_is_enabled () ? split_screen_get_selected_pane () : 0;
      operations_cycle_data_view (pane);
      break;
    case COMMAND_TEMPORAL_COHERENCE:
      temporal_coherence_enabled = !temporal_coherence_enabled;
      break;
    case COMMAND_FULLSCREEN:
      fullscreen = !fullscreen;
      platform_set_fullscreen (platform_state, fullscreen);
      break;
    case COMMAND_SPEED_UP:
      playback_speed += speed_step;
      break;
    case COMMAND_SLOW_DOWN:
      playback_speed = MAX (speed_step, playback_speed - speed_step);
      break;
    case COMMAND_JUMP_TO_FRAME:
      command_frame_input_open = true;
      command_frame_input[0] = '\0';
      command_frame_input_length = 0;
      command_frame_input_error = FRAME_INPUT_ERROR_NONE;
      command_palette_redraw = true;
      break;
    }

  needs_paused_redraw = true;
}

local const char *
commands_name (s32 command, char *buffer, u64 capacity)
{
  assert (command >= 0 && command < COMMAND_COUNT && buffer != NULL
          && capacity > 0);

  if (command == COMMAND_DATA_VIEW)
    snprintf (buffer, capacity, "DATA VIEW (T): %s",
              operations_data_view_name (
                  data_view[split_screen_is_enabled ()
                                ? split_screen_get_selected_pane ()
                                : 0]));
  else if (command == COMMAND_TEMPORAL_COHERENCE)
    snprintf (buffer, capacity, "TEMPORAL COHERENCE (%s)",
              temporal_coherence_enabled ? "ON" : "OFF");
  else
    snprintf (buffer, capacity, "%s", command_names[command]);

  return buffer;
}

local void
commands_draw_text (RendererPlex *renderer, const char *text, s32 x, s32 y,
                    u32 color, s32 scale)
{
  s32 i;

  for (i = 0; text[i] != '\0'; ++i)
    {
      draw_character (text[i], x, y, scale, color, renderer);
      x += RENDERER_FONT_5X7_ADVANCE * scale;
    }
}
