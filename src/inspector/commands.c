#include <assert.h>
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
  COMMAND_MOTION_VECTORS,
  COMMAND_FULLSCREEN,
  COMMAND_SPEED_UP,
  COMMAND_SLOW_DOWN,
  COMMAND_COUNT,
  COMMAND_ROW_PADDING = 10,
  COMMAND_PANEL_MARGIN = 16
};

global const char *const command_names[COMMAND_COUNT] = {
  "RESTART (R)",      "PLAY/PAUSE (SPACE)", "SPLIT SCREEN (S)",
  "MIRROR PANES (M)", "ALIGN PANES (A)",    "MOTION VECTORS (T)",
  "FULLSCREEN (F)",   "SPEED UP (UP)",      "SLOW DOWN (DOWN)",
};

global bool command_palette_open = false;
global bool command_palette_redraw = false;
global bool command_palette_restore = false;
global bool command_restart_requested = false;
global bool command_split_toggle_requested = false;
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
local void commands_draw_text (RendererPlex *renderer, const char *text, s32 x,
                               s32 y, u32 color, s32 scale);

bool
commands_process_input (PlatformState *platform_state)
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

void
commands_draw (RendererPlex *renderer, RendererPool *pool)
{
  CommandPaletteRows rows;
  const char *title = "COMMAND PALETTE (CTRL+P)";
  s32 scale, max_text_width, panel_width, panel_height, panel_left, panel_top,
      font_height, row_height, title_height, row_top, text_width, margin,
      padding, i;
  u32 text_color;

  assert (renderer != NULL && pool != NULL && command_palette_open);

  scale = inspector_ui_scale (renderer);
  margin = inspector_ui_measure (renderer, COMMAND_PANEL_MARGIN);
  padding = inspector_ui_measure (renderer, COMMAND_ROW_PADDING);
  font_height = RENDERER_FONT_5X7_HEIGHT * scale;
  row_height = font_height + padding;
  title_height = font_height + inspector_ui_measure (renderer, 10);
  max_text_width = (s32)strlen (title);
  for (i = 0; i < COMMAND_COUNT; ++i)
    max_text_width = MAX (max_text_width, (s32)strlen (command_names[i]));
  max_text_width *= RENDERER_FONT_5X7_ADVANCE * scale;
  panel_width = MIN (renderer->w, max_text_width + 2 * margin);
  panel_height = inspector_ui_measure (renderer, 16) + title_height
                 + inspector_ui_measure (renderer, 8)
                 + COMMAND_COUNT * row_height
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
    row_top + command_selected * row_height,
    row_top + (command_selected + 1) * row_height - 1,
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

  for (i = 0; i < COMMAND_COUNT; ++i)
    {
      text_width
          = (s32)strlen (command_names[i]) * RENDERER_FONT_5X7_ADVANCE * scale;
      text_color = i == command_selected ? INSPECTOR_COLOR_WHITE
                                         : INSPECTOR_COLOR_MUTED_TEXT;
      commands_draw_text (renderer, command_names[i],
                          panel_left + (panel_width - text_width) / 2,
                          row_top + i * row_height
                              + (row_height - font_height) / 2,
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
          show_data_overlay[1 - pane] = show_data_overlay[pane];
        }
      break;
    case COMMAND_MOTION_VECTORS:
      pane
          = split_screen_is_enabled () ? split_screen_get_selected_pane () : 0;
      show_data_overlay[pane] = !show_data_overlay[pane];
      if (split_screen_is_mirrored ())
        show_data_overlay[1 - pane] = !show_data_overlay[1 - pane];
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
    }

  needs_paused_redraw = true;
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
