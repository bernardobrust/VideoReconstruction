// X11 backend for GNU/Linux. Protocol messages are sent over the X server
// socket

#define _POSIX_C_SOURCE 200112L
#define _DEFAULT_SOURCE

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "platform.h"
#include "utility.h"

// X11 keycodes use the evdev values with an offset of eight
enum X11KeyValues
{
  CTRL = 29 + 8,
  SHIFT = 42 + 8,
  ESC = 1 + 8,
  ONE = 2 + 8,
  TWO = 3 + 8,
  THREE = 4 + 8,
  ZERO = 11 + 8,
  FOUR = 5 + 8,
  FIVE = 6 + 8,
  SIX = 7 + 8,
  SEVEN = 8 + 8,
  EIGHT = 9 + 8,
  NINE = 10 + 8,
  KP_ZERO = 82 + 8,
  KP_ONE = 79 + 8,
  KP_TWO = 80 + 8,
  KP_THREE = 81 + 8,
  KP_FOUR = 75 + 8,
  KP_FIVE = 76 + 8,
  KP_SIX = 77 + 8,
  KP_SEVEN = 71 + 8,
  KP_EIGHT = 72 + 8,
  KP_NINE = 73 + 8,
  KEY_BACKSPACE = 14 + 8,
  P = 25 + 8,
  KEY_ENTER = 28 + 8,
  KEY_LEFT = 105 + 8,
  KEY_RIGHT = 106 + 8,
  KEY_UP = 103 + 8,
  KEY_DOWN = 108 + 8,
  KEY_SPACE = 57 + 8,
  KEY_F = 33 + 8,
  KEY_T = 20 + 8,
  KEY_R = 19 + 8,
  KEY_S = 31 + 8,
  KEY_M = 50 + 8,
  KEY_A = 30 + 8,
};

enum
{
  X11_PROTOCOL_MAJOR = 11,
  X11_PROTOCOL_MINOR = 0,
  X11_AUTH_FAMILY_LOCAL = 256,
  X11_AUTH_FAMILY_WILD = 65535,
  X11_EVENT_EXPOSURE = 12,
  X11_EVENT_DESTROY_NOTIFY = 17,
  X11_EVENT_CLIENT_MESSAGE = 33,
  X11_REPLY = 1,
  X11_ERROR = 0,
  X11_COPY_FROM_PARENT = 0,
  X11_INPUT_OUTPUT = 1,
  X11_Z_PIXMAP = 2,
  X11_ATOM_STRING = 31,
  X11_ATOM_WM_NAME = 39,
  X11_CW_BACK_PIXEL = 1 << 1,
  X11_CW_EVENT_MASK = 1 << 11,
  X11_EVENT_MASK_KEY_PRESS = 1 << 0,
  X11_EVENT_MASK_KEY_RELEASE = 1 << 1,
  X11_EVENT_MASK_BUTTON_PRESS = 1 << 2,
  X11_EVENT_MASK_BUTTON_RELEASE = 1 << 3,
  X11_EVENT_MASK_ENTER_WINDOW = 1 << 4,
  X11_EVENT_MASK_POINTER_MOTION = 1 << 6,
  X11_EVENT_MASK_BUTTON_MOTION = 1 << 13,
  X11_EVENT_MASK_EXPOSURE = 1 << 15,
  X11_EVENT_MASK_STRUCTURE_NOTIFY = 1 << 17,
  X11_EVENT_MASK_SUBSTRUCTURE_NOTIFY = 1 << 19,
  X11_EVENT_MASK_SUBSTRUCTURE_REDIRECT = 1 << 20,
  X11_GC_FOREGROUND = 1 << 2,
  X11_QUERY_EXTENSION = 98,
  X11_SHM_ATTACH = 1,
  X11_SHM_DETACH = 2,
  X11_SHM_PUT_IMAGE = 3,
};

typedef struct
{
  s32 fd;
  u32 root;
  u32 root_visual;
  u32 window;
  u32 gc;
  u32 resource_base;
  u32 resource_mask;
  u32 resource_counter;
  u32 wm_protocols;
  u32 wm_delete_window;
  u32 net_wm_state;
  u32 net_wm_state_fullscreen;
  u32 screen_width;
  u32 screen_height;
  bool fullscreen;
  u8 *request_buffer;
  u64 request_capacity;
  u16 max_request_words;
  u32 width;
  u32 height;
  u32 depth;
  u32 bits_per_pixel;
  u32 scanline_pad;
  u8 *image_buffer;
  u8 read_buf[8192];
  u64 read_len;
  u8 shm_opcode;
  u32 shmseg;
  s32 shmid;
  u8 *shm_data;
  u64 shm_size;
  bool has_shm;
} InternalState;

local bool
send_all (s32 fd, const void *data, u64 size)
{
  const u8 *p = data;
  while (size > 0)
    {
      ssize_t written = send (fd, p, size, 0);

      if (written < 0 && errno == EINTR)
        continue;

      if (written <= 0)
        return false;

      p += (size_t)written;
      size -= (size_t)written;
    }

  return true;
}

local bool
read_all (s32 fd, void *data, u64 size)
{
  u8 *p = data;
  while (size > 0)
    {
      ssize_t received = recv (fd, p, size, 0);

      if (received < 0 && errno == EINTR)
        continue;

      if (received <= 0)
        return false;

      p += (size_t)received;
      size -= (size_t)received;
    }

  return true;
}

local bool
read_xauthority (u8 token[16])
{
  const byte *path = getenv ("XAUTHORITY");
  byte default_path[PATH_MAX];

  if (path == NULL || path[0] == '\0')
    {
      const byte *home = getenv ("HOME");

      if (home == NULL
          || snprintf (default_path, sizeof (default_path), "%s/.Xauthority",
                       home)
                 >= (int)sizeof (default_path))
        return false;

      path = default_path;
    }

  FILE *file = fopen (path, "rb");

  if (file == NULL)
    return false;

  bool found = false;
  u8 length_buf[2];
  while (fread (length_buf, 1, sizeof (length_buf), file)
         == sizeof (length_buf))
    {
      u16 family = read_u16_be (length_buf);
      // An Xauthority entry is family, address, display number, auth name,
      // and auth data; all fields after family are length-prefixed.
      u8 *fields[4] = { NULL, NULL, NULL, NULL };
      u16 lengths[4] = { 0, 0, 0, 0 };
      bool valid = true;
      for (u32 i = 0; i < 4; ++i)
        {
          if (fread (length_buf, 1, sizeof (length_buf), file)
              != sizeof (length_buf))
            {
              valid = false;
              break;
            }

          lengths[i] = read_u16_be (length_buf);
          fields[i] = malloc (lengths[i] == 0 ? 1 : lengths[i]);
          assert (fields[i] != NULL);

          if (fread (fields[i], 1, lengths[i], file) != lengths[i])
            {
              valid = false;
              break;
            }
        }

      if (valid
          && (family == X11_AUTH_FAMILY_LOCAL
              || family == X11_AUTH_FAMILY_WILD)
          && lengths[2] == strlen ("MIT-MAGIC-COOKIE-1")
          && memcmp (fields[2], "MIT-MAGIC-COOKIE-1", lengths[2]) == 0
          && lengths[3] == 16)
        {
          memcpy (token, fields[3], 16);
          found = true;
        }

      for (u32 i = 0; i < 4; ++i)
        free (fields[i]);

      if (!valid || found)
        break;
    }

  fclose (file);

  return found;
}

local s32
display_connect (void)
{
  const byte *display = getenv ("DISPLAY");

  if (display == NULL || display[0] != ':')
    {
      fprintf (stderr, "Only local X11 displays (DISPLAY=:N) are supported\n");
      return -1;
    }

  byte *end = NULL;
  s64 number = strtol (display + 1, &end, 10);
  if (end == display + 1 || number < 0 || number > INT_MAX
      || (*end != '\0' && *end != '.'))
    {
      fprintf (stderr, "Invalid DISPLAY value: %s\n", display);
      return -1;
    }

  struct sockaddr_un address = { 0 };
  address.sun_family = AF_UNIX;

  if (snprintf (address.sun_path, sizeof (address.sun_path),
                "/tmp/.X11-unix/X%ld", number)
      >= (int)sizeof (address.sun_path))
    return -1;

  s32 fd = socket (AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0
      || connect (fd, (struct sockaddr *)&address, sizeof (address)) < 0)
    {
      if (fd >= 0)
        close (fd);

      perror ("Could not connect to X11 display");

      return -1;
    }

  return fd;
}

local u32
next_resource_id (InternalState *state)
{
  u32 id = state->resource_base;
  u32 value = ++state->resource_counter;

  for (u32 bit = 0; bit < 32; ++bit)
    if (state->resource_mask & (1u << bit))
      {
        id |= (value & 1u) << bit;
        value >>= 1;
      }

  return id;
}

local bool
send_request (InternalState *state, u8 opcode, u8 detail, const u8 *body,
              u64 body_size)
{
  u64 size = 4 + body_size;

  assert (size % 4 == 0 && size / 4 <= state->max_request_words);
  assert (state->request_buffer != NULL && size <= state->request_capacity);

  u8 *request = state->request_buffer;

  request[0] = opcode;
  request[1] = detail;

  write_u16_le (request + 2, (u16)(size / 4));

  memmove (request + 4, body, body_size);
  return send_all (state->fd, request, size);
}

local bool
read_reply (InternalState *state, u8 reply[32])
{
  if (!read_all (state->fd, reply, 32))
    return false;

  u32 long_words = read_u32_le (reply + 4);
  if (reply[0] != X11_REPLY || long_words != 0)
    {
      if (long_words > 0)
        {
          u64 extra = (size_t)long_words * 4;
          u8 discard[256];

          while (extra > 0)
            {
              u64 chunk = extra < sizeof (discard) ? extra : sizeof (discard);

              if (!read_all (state->fd, discard, chunk))
                break;

              extra -= chunk;
            }
        }
      fprintf (stderr, "X11 server rejected a request (error %u)\n", reply[1]);

      return false;
    }

  return true;
}

local bool
intern_atom (InternalState *state, const byte *name, u32 *atom)
{
  u64 name_length = strlen (name),
      body_size = 4 + round_up_to_multiple_u32 ((u32)name_length, 4);
  u8 *body = calloc (1, body_size);
  assert (body != NULL);

  write_u16_le (body, (u16)name_length);

  memcpy (body + 4, name, name_length);
  bool result = send_request (state, 16, 0, body, body_size);
  free (body);

  u8 reply[32];

  if (!result || !read_reply (state, reply))
    return false;

  *atom = read_u32_le (reply + 8);

  return true;
}

local bool
query_extension (InternalState *state, const byte *name, u8 *major_opcode)
{
  u64 name_length = strlen (name),
      body_size = 4 + round_up_to_multiple_u32 ((u32)name_length, 4);
  u8 *body = calloc (1, body_size);
  assert (body != NULL);

  write_u16_le (body, (u16)name_length);

  memcpy (body + 4, name, name_length);
  bool result = send_request (state, X11_QUERY_EXTENSION, 0, body, body_size);
  free (body);

  u8 reply[32];

  if (!result || !read_reply (state, reply))
    return false;

  if (reply[8] == 0)
    return false;

  if (major_opcode != NULL)
    *major_opcode = reply[9];

  return true;
}

local bool
set_title (InternalState *state, const byte *title)
{
  u64 title_length = strlen (title),
      body_size = 20 + round_up_to_multiple_u32 ((u32)title_length, 4);
  u8 *body = calloc (1, body_size);
  assert (body != NULL);

  write_u32_le (body, state->window);
  write_u32_le (body + 4, X11_ATOM_WM_NAME);
  write_u32_le (body + 8, X11_ATOM_STRING);

  body[12] = 8;

  write_u32_le (body + 16, (u32)title_length);

  memcpy (body + 20, title, title_length);
  bool result = send_request (state, 18, 0, body, body_size);

  free (body);

  return result;
}

local bool
create_window (InternalState *state, s32 x, s32 y, s32 w, s32 h)
{
  u8 body[36] = { 0 };
  state->window = next_resource_id (state);

  write_u32_le (body, state->window);
  write_u32_le (body + 4, state->root);
  write_u16_le (body + 8, (u16)x);
  write_u16_le (body + 10, (u16)y);
  write_u16_le (body + 12, (u16)w);
  write_u16_le (body + 14, (u16)h);
  write_u16_le (body + 18, X11_INPUT_OUTPUT);
  write_u32_le (body + 24, X11_CW_BACK_PIXEL | X11_CW_EVENT_MASK);
  write_u32_le (
      body + 32,
      X11_EVENT_MASK_EXPOSURE | X11_EVENT_MASK_STRUCTURE_NOTIFY
          | X11_EVENT_MASK_KEY_PRESS | X11_EVENT_MASK_KEY_RELEASE
          | X11_EVENT_MASK_BUTTON_PRESS | X11_EVENT_MASK_BUTTON_RELEASE
          | X11_EVENT_MASK_ENTER_WINDOW | X11_EVENT_MASK_POINTER_MOTION
          | X11_EVENT_MASK_BUTTON_MOTION);
  write_u32_le (body + 20, state->root_visual);

  return send_request (state, 1, (u8)state->depth, body, sizeof (body));
}

local bool
create_gc (InternalState *state)
{
  u8 body[16] = { 0 };
  state->gc = next_resource_id (state);
  write_u32_le (body, state->gc);
  write_u32_le (body + 4, state->root);
  write_u32_le (body + 8, X11_GC_FOREGROUND);
  write_u32_le (body + 12, 0x00ffffff);

  return send_request (state, 55, 0, body, sizeof (body));
}

local void
dispatch_event (PlatformState *platform_state, const u8 event[32])
{
  InternalState *state = platform_state->internal_state;
  u8 type = event[0] & 0x7f;

  if (type == X11_ERROR)
    {
      fprintf (stderr,
               "X11 error %u from request %u (minor %u, resource 0x%x)\n",
               event[1], event[10], read_u16_le (event + 8),
               read_u32_le (event + 4));
      platform_state->running = false;
    }

  else if (type == X11_EVENT_DESTROY_NOTIFY)
    platform_state->running = false;

  else if (type == X11_EVENT_CLIENT_MESSAGE
           && read_u32_le (event + 8) == state->wm_protocols
           && read_u32_le (event + 12) == state->wm_delete_window)
    platform_state->running = false;

  else if (type == 2 || type == 3)
    {
      u8 keycode = event[1];
      bool is_press = (type == 2);
      EventType ev;
      bool valid = true;

      switch (keycode)
        {
        case CTRL:
          ev = is_press ? KeyCtrlPress : KeyCtrlRelease;
          break;
        case SHIFT:
          ev = is_press ? KeyShiftPress : KeyShiftRelease;
          break;
        case ESC:
          ev = is_press ? KeyEscPress : KeyEscRelease;
          break;
        case ONE:
        case KP_ONE:
          ev = is_press ? KeyOnePress : KeyOneRelease;
          break;
        case TWO:
        case KP_TWO:
          ev = is_press ? KeyTwoPress : KeyTwoRelease;
          break;
        case THREE:
        case KP_THREE:
          ev = is_press ? KeyThreePress : KeyThreeRelease;
          break;
        case ZERO:
        case KP_ZERO:
          ev = is_press ? KeyZeroPress : KeyZeroRelease;
          break;
        case FOUR:
        case KP_FOUR:
          ev = is_press ? KeyFourPress : KeyFourRelease;
          break;
        case FIVE:
        case KP_FIVE:
          ev = is_press ? KeyFivePress : KeyFiveRelease;
          break;
        case SIX:
        case KP_SIX:
          ev = is_press ? KeySixPress : KeySixRelease;
          break;
        case SEVEN:
        case KP_SEVEN:
          ev = is_press ? KeySevenPress : KeySevenRelease;
          break;
        case EIGHT:
        case KP_EIGHT:
          ev = is_press ? KeyEightPress : KeyEightRelease;
          break;
        case NINE:
        case KP_NINE:
          ev = is_press ? KeyNinePress : KeyNineRelease;
          break;
        case KEY_BACKSPACE:
          ev = is_press ? KeyBackspacePress : KeyBackspaceRelease;
          break;
        case P:
          ev = is_press ? KeyPPress : KeyPRelease;
          break;
        case KEY_ENTER:
          ev = is_press ? KeyEnterPress : KeyEnterRelease;
          break;
        case KEY_LEFT:
          ev = is_press ? KeyLeftPress : KeyLeftRelease;
          break;
        case KEY_RIGHT:
          ev = is_press ? KeyRightPress : KeyRightRelease;
          break;
        case KEY_UP:
          ev = is_press ? KeyUpPress : KeyUpRelease;
          break;
        case KEY_DOWN:
          ev = is_press ? KeyDownPress : KeyDownRelease;
          break;
        case KEY_SPACE:
          ev = is_press ? KeySpacePress : KeySpaceRelease;
          break;
        case KEY_F:
          ev = is_press ? KeyFPress : KeyFRelease;
          break;
        case KEY_T:
          ev = is_press ? KeyTPress : KeyTRelease;
          break;
        case KEY_R:
          ev = is_press ? KeyRPress : KeyRRelease;
          break;
        case KEY_S:
          ev = is_press ? KeySPress : KeySRelease;
          break;
        case KEY_M:
          ev = is_press ? KeyMPress : KeyMRelease;
          break;
        case KEY_A:
          ev = is_press ? KeyAPress : KeyARelease;
          break;
        default:
          valid = false;
          break;
        }

      if (valid)
        platform_event_push (ev, 0, 0);
    }
  else if (type == 6 || type == 7)
    {
      s16 mx = (s16)read_u16_le (event + 24),
          my = (s16)read_u16_le (event + 26);
      platform_event_push (MouseMove, mx, my);
    }
  else if (type == 4 || type == 5)
    {
      s16 mx = (s16)read_u16_le (event + 24);
      s16 my = (s16)read_u16_le (event + 26);
      u8 button = event[1];
      EventType ev;
      bool is_press = (type == 4);
      if (button == 1)
        ev = is_press ? MouseLeftPress : MouseLeftRelease;
      else if (button == 3)
        ev = is_press ? MouseRightPress : MouseRightRelease;
      else if (button == 4 && is_press)
        ev = MouseWheelUp;
      else if (button == 5 && is_press)
        ev = MouseWheelDown;
      else
        return;
      platform_event_push (ev, mx, my);
    }
}

// ----------------------------------------------------------------
// Platform layer
void
platform_init (PlatformState *platform_state, const byte *window_name, s32 x,
               s32 y, s32 w, s32 h, byte *image_buffer)
{
  assert (w > 0 && h > 0 && w <= USHRT_MAX && h <= USHRT_MAX);

  InternalState *state = platform_storage_init (
      platform_state, sizeof (*state), _Alignof (InternalState), 512u * 1024u);
  assert (state != NULL);
  platform_state->internal_state = state;
  state->fd = -1;
  state->shmid = -1;
  state->fd = display_connect ();
  assert (state->fd >= 0);

  u8 token[16] = { 0 };
  bool has_token = read_xauthority (token);
  const byte *auth_name = has_token ? "MIT-MAGIC-COOKIE-1" : "";
  u32 auth_name_length = (u32)strlen (auth_name);
  u32 auth_data_length = has_token ? sizeof (token) : 0;
  u64 setup_size = 12 + round_up_to_multiple_u32 (auth_name_length, 4)
                   + round_up_to_multiple_u32 (auth_data_length, 4);
  u8 *setup = calloc (1, setup_size);
  assert (setup != NULL);

  setup[0] = 'l';

  write_u16_le (setup + 2, X11_PROTOCOL_MAJOR);
  write_u16_le (setup + 4, X11_PROTOCOL_MINOR);
  write_u16_le (setup + 6, (u16)auth_name_length);
  write_u16_le (setup + 8, (u16)auth_data_length);

  memcpy (setup + 12, auth_name, auth_name_length);
  memcpy (setup + 12 + round_up_to_multiple_u32 (auth_name_length, 4), token,
          auth_data_length);
  bool setup_sent = send_all (state->fd, setup, setup_size);

  free (setup);

  assert (setup_sent);

  u8 prefix[8];

  bool prefix_read = read_all (state->fd, prefix, sizeof (prefix));
  assert (prefix_read);

  u64 additional_size = (size_t)read_u16_le (prefix + 6) * 4;
  u8 *additional = malloc (additional_size);
  assert (additional != NULL);

  bool setup_succeeded = prefix[0] == 1;
  bool additional_read = read_all (state->fd, additional, additional_size);
  assert (setup_succeeded && additional_read);
  if (!setup_succeeded)
    {
      fprintf (stderr, "X11 setup failed: %.*s\n", (int)prefix[1],
               (byte *)additional);
    }

  assert (additional_size >= 32);

  state->resource_base = read_u32_le (additional + 4);
  state->resource_mask = read_u32_le (additional + 8);
  state->max_request_words = read_u16_le (additional + 18);
  state->request_capacity = (u64)state->max_request_words * 4;
  state->request_buffer
      = arena_alloc (&platform_state->arena, state->request_capacity, 4);
  assert (state->request_buffer != NULL);

  u32 vendor_length = read_u16_le (additional + 16),
      root_count = additional[20], format_count = additional[21];

  u64 offset = 32 + round_up_to_multiple_u32 (vendor_length, 4);

  assert (root_count > 0
          && offset + (size_t)format_count * 8 <= additional_size);

  offset += (size_t)format_count * 8;

  assert (offset + 40 <= additional_size);

  state->root = read_u32_le (additional + offset);
  state->screen_width = read_u16_le (additional + offset + 20);
  state->screen_height = read_u16_le (additional + offset + 22);
  state->root_visual = read_u32_le (additional + offset + 32);
  state->depth = additional[offset + 38];
  state->bits_per_pixel = 32;
  state->scanline_pad = 32;

  for (u32 i = 0; i < format_count; ++i)
    if (additional[32 + round_up_to_multiple_u32 (vendor_length, 4) + i * 8]
        == state->depth)
      {
        state->bits_per_pixel
            = additional[32 + round_up_to_multiple_u32 (vendor_length, 4)
                         + i * 8 + 1];
        state->scanline_pad
            = additional[32 + round_up_to_multiple_u32 (vendor_length, 4)
                         + i * 8 + 2];
      }

  free (additional);

  state->width = (u32)w;
  state->height = (u32)h;
  state->image_buffer = (u8 *)image_buffer;
  state->shmid = -1;

  if (query_extension (state, "MIT-SHM", &state->shm_opcode))
    {
      u32 row_bytes
          = round_up_to_multiple_u32 (state->width * state->bits_per_pixel,
                                      state->scanline_pad)
            / 8;
      state->shm_size = (size_t)row_bytes * state->height;
      state->shmid = shmget (IPC_PRIVATE, state->shm_size, IPC_CREAT | 0600);

      if (state->shmid >= 0)
        {
          state->shm_data = (u8 *)shmat (state->shmid, NULL, 0);
          if (state->shm_data != (void *)-1)
            {
              state->shmseg = next_resource_id (state);
              u8 attach_body[12] = { 0 };
              write_u32_le (attach_body, state->shmseg);
              write_u32_le (attach_body + 4, (u32)state->shmid);
              attach_body[8] = 0;

              if (send_request (state, state->shm_opcode, X11_SHM_ATTACH,
                                attach_body, sizeof (attach_body)))
                state->has_shm = true;
            }
          else
            state->shm_data = NULL;
        }
    }

  platform_state->internal_state = state;
  platform_state->running = true;

  bool window_created = create_window (state, x, y, w, h);
  bool title_set = set_title (state, window_name);
  bool protocols_atom
      = intern_atom (state, "WM_PROTOCOLS", &state->wm_protocols);
  bool delete_atom
      = intern_atom (state, "WM_DELETE_WINDOW", &state->wm_delete_window);
  bool net_wm_atom
      = intern_atom (state, "_NET_WM_STATE", &state->net_wm_state);
  bool fullscreen_atom = intern_atom (state, "_NET_WM_STATE_FULLSCREEN",
                                      &state->net_wm_state_fullscreen);
  assert (window_created && title_set && protocols_atom && delete_atom
          && net_wm_atom && fullscreen_atom);

  if (state->has_shm && state->shmid >= 0)
    shmctl (state->shmid, IPC_RMID, NULL);

  u8 protocols[24] = { 0 };
  write_u32_le (protocols, state->window);
  write_u32_le (protocols + 4, state->wm_protocols);
  write_u32_le (protocols + 8, 4);

  protocols[12] = 32;

  write_u32_le (protocols + 16, 1);
  write_u32_le (protocols + 20, state->wm_delete_window);

  bool protocols_sent
      = send_request (state, 18, 0, protocols, sizeof (protocols));
  bool gc_created = create_gc (state);
  bool window_mapped = send_request (
      state, 8, 0,
      (u8[]){ (u8)state->window, (u8)(state->window >> 8),
              (u8)(state->window >> 16), (u8)(state->window >> 24) },
      4);
  assert (protocols_sent && gc_created && window_mapped);
}

void
platform_shutdown (PlatformState *platform_state)
{
  InternalState *state = platform_state->internal_state;

  if (state == NULL)
    return;

  if (state->has_shm && state->shmseg != 0 && state->shm_opcode != 0)
    {
      u8 body[4] = { 0 };
      write_u32_le (body, state->shmseg);
      send_request (state, state->shm_opcode, X11_SHM_DETACH, body,
                    sizeof (body));
    }

  if (state->shm_data != NULL && state->shm_data != (void *)-1)
    shmdt (state->shm_data);

  if (state->shmid >= 0)
    shmctl (state->shmid, IPC_RMID, NULL);

  if (state->window != 0)
    {
      u8 body[4];
      write_u32_le (body, state->window);
      send_request (state, 4, 0, body, sizeof (body));
    }

  close (state->fd);
  platform_storage_release (platform_state);
  platform_state->internal_state = NULL;
  platform_state->running = false;
}

bool
platform_update (PlatformState *platform_state)
{
  InternalState *state = platform_state->internal_state;

  if (state == NULL)
    return false;

  while (true)
    {
      ssize_t received
          = recv (state->fd, state->read_buf + state->read_len,
                  sizeof (state->read_buf) - state->read_len, MSG_DONTWAIT);
      if (received > 0)
        state->read_len += (size_t)received;
      else if (received == 0)
        {
          platform_state->running = false;
          break;
        }
      else if (errno == EAGAIN || errno == EWOULDBLOCK)
        break;
      else if (errno == EINTR)
        continue;
      else
        {
          platform_state->running = false;
          break;
        }
      if (state->read_len == sizeof (state->read_buf))
        break;
    }

  while (state->read_len >= 32)
    {
      // X11 represents key auto-repeat as a release followed by a press with
      // the same keycode and timestamp. Treat that pair as a continued hold;
      // forwarding the release would briefly clear the input state each time
      // the server repeats the key. Keep a trailing release until we can tell
      // whether its matching press arrived in the next socket read.
      if ((state->read_buf[0] & 0x7f) == 3 && state->read_len == 32)
        break;

      if ((state->read_buf[0] & 0x7f) == 3 && state->read_len >= 64
          && (state->read_buf[32] & 0x7f) == 2
          && state->read_buf[1] == state->read_buf[33]
          && read_u32_le (state->read_buf + 4)
                 == read_u32_le (state->read_buf + 36))
        {
          memmove (state->read_buf, state->read_buf + 64,
                   state->read_len - 64);
          state->read_len -= 64;
          continue;
        }

      dispatch_event (platform_state, state->read_buf);
      memmove (state->read_buf, state->read_buf + 32, state->read_len - 32);
      state->read_len -= 32;
    }

  platform_dispatch_events ();

  return platform_state->running;
}

void
platform_stop (PlatformState *platform_state)
{
  platform_state->running = false;
}

ScreenResolution
platform_get_screen_resolution (PlatformState *platform_state)
{
  ScreenResolution resolution = { 0, 0 };
  if (platform_state == NULL || platform_state->internal_state == NULL)
    return resolution;
  InternalState *state = platform_state->internal_state;
  resolution.width = (s32)state->screen_width;
  resolution.height = (s32)state->screen_height;
  return resolution;
}

void
platform_set_fullscreen (PlatformState *platform_state, bool fullscreen)
{
  if (platform_state == NULL || platform_state->internal_state == NULL)
    return;
  InternalState *state = platform_state->internal_state;
  if (state->fullscreen == fullscreen)
    return;

  u8 body[40] = { 0 };
  write_u32_le (body, state->root);
  write_u32_le (body + 4, X11_EVENT_MASK_SUBSTRUCTURE_REDIRECT
                              | X11_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
  body[8] = X11_EVENT_CLIENT_MESSAGE;
  body[9] = 32;
  write_u32_le (body + 12, state->window);
  write_u32_le (body + 16, state->net_wm_state);
  write_u32_le (body + 20, fullscreen ? 1 : 0);
  write_u32_le (body + 24, state->net_wm_state_fullscreen);
  write_u32_le (body + 32, 1);
  if (send_request (state, 25, 0, body, sizeof (body)))
    state->fullscreen = fullscreen;
}

void
platform_present (PlatformState *platform_state)
{
  InternalState *state = platform_state->internal_state;

  if (state == NULL || !platform_state->running)
    return;

  u32 bytes_per_pixel = (state->bits_per_pixel + 7) / 8,
      row_bytes
      = round_up_to_multiple_u32 (state->width * state->bits_per_pixel,
                                  state->scanline_pad)
        / 8;

  if (state->has_shm && state->shm_data != NULL)
    {
      for (u32 row = 0; row < state->height; ++row)
        memcpy (state->shm_data + (size_t)row * row_bytes,
                state->image_buffer + (size_t)row * state->width * 4,
                state->width * (bytes_per_pixel < 4 ? bytes_per_pixel : 4));

      ubyte body[36] = { 0 };
      write_u32_le (body, state->window);
      write_u32_le (body + 4, state->gc);
      write_u16_le (body + 8, (u16)state->width);
      write_u16_le (body + 10, (u16)state->height);
      write_u16_le (body + 12, 0);
      write_u16_le (body + 14, 0);
      write_u16_le (body + 16, (u16)state->width);
      write_u16_le (body + 18, (u16)state->height);
      write_u16_le (body + 20, 0);
      write_u16_le (body + 22, 0);
      body[24] = (ubyte)state->depth;
      body[25] = X11_Z_PIXMAP;
      body[26] = 0;
      body[27] = 0;
      write_u32_le (body + 28, state->shmseg);
      write_u32_le (body + 32, 0);

      bool sent = send_request (state, state->shm_opcode, X11_SHM_PUT_IMAGE,
                                body, sizeof (body));
      if (!sent)
        platform_state->running = false;

      return;
    }

  u32 max_data = state->max_request_words * 4 - 24,
      rows = max_data / row_bytes;

  if (rows == 0)
    return;

  for (u32 y = 0; y < state->height; y += rows)
    {
      u32 chunk_height = state->height - y < rows ? state->height - y : rows;
      u64 image_size = (size_t)row_bytes * chunk_height;
      u8 *body = state->request_buffer + 4;
      memset (body, 0, (size_t)(20 + image_size));

      write_u32_le (body, state->window);
      write_u32_le (body + 4, state->gc);
      write_u16_le (body + 8, (u16)state->width);
      write_u16_le (body + 10, (u16)chunk_height);
      write_u16_le (body + 14, (u16)y);
      body[17] = (ubyte)state->depth;

      for (u32 row = 0; row < chunk_height; ++row)
        memcpy (body + 20 + (size_t)row * row_bytes,
                state->image_buffer + ((size_t)y + row) * state->width * 4,
                state->width * (bytes_per_pixel < 4 ? bytes_per_pixel : 4));

      bool sent
          = send_request (state, 72, X11_Z_PIXMAP, body, 20 + image_size);

      if (!sent)
        {
          platform_state->running = false;
          return;
        }
    }
}
