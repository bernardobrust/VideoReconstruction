// Windows implementation of the platform window, input, and system APIs

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <timeapi.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "dyn_arr.h"
#include "platform.h"

// This definition is required for the Windows API call below
#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "winmm.lib")
#endif

typedef struct
{
  HWND hwnd;
  HDC hdc;
  s32 width;
  s32 height;
  byte *image_buffer;
  BITMAPINFO bitmap_info;
  bool time_period_set;
  bool fullscreen;
  s32 wheel_remainder;
  DWORD windowed_style;
  WINDOWPLACEMENT windowed_placement;
} InternalState;

global LARGE_INTEGER win32_perf_frequency;
global bool win32_perf_frequency_initialized = false;

local void
win32_init_perf_frequency (void)
{
  if (!win32_perf_frequency_initialized)
    {
      QueryPerformanceFrequency (&win32_perf_frequency);
      win32_perf_frequency_initialized = true;
    }
}

local void
win32_enable_dpi_awareness (void)
{
  HMODULE user32 = GetModuleHandleA ("user32.dll");
  if (user32 != NULL)
    {
      typedef BOOL (WINAPI * SetProcessDpiAwarenessContextProc) (
          DPI_AWARENESS_CONTEXT);
      SetProcessDpiAwarenessContextProc set_dpi_awareness_context
          = (SetProcessDpiAwarenessContextProc)(void *)GetProcAddress (
              user32, "SetProcessDpiAwarenessContext");

      if (set_dpi_awareness_context != NULL)
        {
          set_dpi_awareness_context (
              DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
          return;
        }

      typedef BOOL (WINAPI * SetProcessDPIAwareProc) (VOID);
      SetProcessDPIAwareProc set_dpi_aware
          = (SetProcessDPIAwareProc)(void *)GetProcAddress (
              user32, "SetProcessDPIAware");

      if (set_dpi_aware != NULL)
        {
          set_dpi_aware ();
        }
    }
}

local LRESULT CALLBACK
win32_window_proc (HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
  PlatformState *platform_state = NULL;

  if (msg == WM_NCCREATE)
    {
      CREATESTRUCTA *create = (CREATESTRUCTA *)l_param;
      platform_state = (PlatformState *)create->lpCreateParams;
      SetWindowLongPtrA (hwnd, GWLP_USERDATA, (LONG_PTR)platform_state);
    }
  else
    {
      platform_state
          = (PlatformState *)GetWindowLongPtrA (hwnd, GWLP_USERDATA);
    }

  switch (msg)
    {
    case WM_CLOSE:
      {
        if (platform_state != NULL)
          platform_state->running = false;
        return 0;
      }

    case WM_DESTROY:
      {
        if (platform_state != NULL)
          platform_state->running = false;
        return 0;
      }

    case WM_ERASEBKGND:
      return 1;

    case WM_PAINT:
      {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint (hwnd, &ps);

        if (platform_state != NULL && platform_state->internal_state != NULL)
          {
            InternalState *state
                = (InternalState *)platform_state->internal_state;

            if (state->image_buffer != NULL)
              {
                RECT client_rect;
                GetClientRect (hwnd, &client_rect);
                s32 client_w = client_rect.right - client_rect.left;
                s32 client_h = client_rect.bottom - client_rect.top;

                StretchDIBits (hdc, 0, 0, client_w, client_h, 0, 0,
                               state->width, state->height,
                               state->image_buffer, &state->bitmap_info,
                               DIB_RGB_COLORS, SRCCOPY);
              }
          }

        EndPaint (hwnd, &ps);
        return 0;
      }

    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
      {
        WORD vk_code = LOWORD (w_param);
        bool is_press = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
        bool was_down = (l_param & (1 << 30)) != 0;

        if (is_press && was_down)
          break;

        EventType ev = (EventType)0;
        bool valid = true;

        switch (vk_code)
          {
          case VK_CONTROL:
            ev = is_press ? KeyCtrlPress : KeyCtrlRelease;
            break;
          case VK_SHIFT:
            ev = is_press ? KeyShiftPress : KeyShiftRelease;
            break;
          case VK_ESCAPE:
            ev = is_press ? KeyEscPress : KeyEscRelease;
            break;
          case '1':
          case VK_NUMPAD1:
            ev = is_press ? KeyOnePress : KeyOneRelease;
            break;
          case '2':
          case VK_NUMPAD2:
            ev = is_press ? KeyTwoPress : KeyTwoRelease;
            break;
          case '3':
          case VK_NUMPAD3:
            ev = is_press ? KeyThreePress : KeyThreeRelease;
            break;
          case '0':
          case VK_NUMPAD0:
            ev = is_press ? KeyZeroPress : KeyZeroRelease;
            break;
          case '4':
          case VK_NUMPAD4:
            ev = is_press ? KeyFourPress : KeyFourRelease;
            break;
          case '5':
          case VK_NUMPAD5:
            ev = is_press ? KeyFivePress : KeyFiveRelease;
            break;
          case '6':
          case VK_NUMPAD6:
            ev = is_press ? KeySixPress : KeySixRelease;
            break;
          case '7':
          case VK_NUMPAD7:
            ev = is_press ? KeySevenPress : KeySevenRelease;
            break;
          case '8':
          case VK_NUMPAD8:
            ev = is_press ? KeyEightPress : KeyEightRelease;
            break;
          case '9':
          case VK_NUMPAD9:
            ev = is_press ? KeyNinePress : KeyNineRelease;
            break;
          case VK_BACK:
            ev = is_press ? KeyBackspacePress : KeyBackspaceRelease;
            break;
          case 'P':
            ev = is_press ? KeyPPress : KeyPRelease;
            break;
          case VK_RETURN:
            ev = is_press ? KeyEnterPress : KeyEnterRelease;
            break;
          case VK_LEFT:
            ev = is_press ? KeyLeftPress : KeyLeftRelease;
            break;
          case VK_RIGHT:
            ev = is_press ? KeyRightPress : KeyRightRelease;
            break;
          case VK_UP:
            ev = is_press ? KeyUpPress : KeyUpRelease;
            break;
          case VK_DOWN:
            ev = is_press ? KeyDownPress : KeyDownRelease;
            break;
          case VK_SPACE:
            ev = is_press ? KeySpacePress : KeySpaceRelease;
            break;
          case 'F':
            ev = is_press ? KeyFPress : KeyFRelease;
            break;
          case 'T':
            ev = is_press ? KeyTPress : KeyTRelease;
            break;
          case 'R':
            ev = is_press ? KeyRPress : KeyRRelease;
            break;
          case 'S':
            ev = is_press ? KeySPress : KeySRelease;
            break;
          case 'M':
            ev = is_press ? KeyMPress : KeyMRelease;
            break;
          case 'A':
            ev = is_press ? KeyAPress : KeyARelease;
            break;
          default:
            valid = false;
            break;
          }

        if (valid)
          platform_event_push (ev, 0, 0);

        if (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP)
          {
            if (vk_code == VK_F4 && (l_param & (1 << 29)))
              return DefWindowProcA (hwnd, msg, w_param, l_param);
            if (!valid)
              return DefWindowProcA (hwnd, msg, w_param, l_param);
            return 0;
          }

        return 0;
      }

    case WM_MOUSEMOVE:
      {
        if (platform_state != NULL && platform_state->internal_state != NULL)
          {
            InternalState *state
                = (InternalState *)platform_state->internal_state;
            RECT client_rect;
            GetClientRect (hwnd, &client_rect);
            s32 client_w = client_rect.right - client_rect.left;
            s32 client_h = client_rect.bottom - client_rect.top;
            if (client_w > 0 && client_h > 0)
              {
                s32 mx = (s16)LOWORD (l_param);
                s32 my = (s16)HIWORD (l_param);
                s32 buf_x = (mx * state->width) / client_w;
                s32 buf_y = (my * state->height) / client_h;
                platform_event_push (MouseMove, buf_x, buf_y);
              }
          }
        return 0;
      }

    case WM_MOUSEWHEEL:
      {
        if (platform_state != NULL && platform_state->internal_state != NULL)
          {
            InternalState *state
                = (InternalState *)platform_state->internal_state;
            RECT client_rect;
            POINT point = { (s16)LOWORD (l_param), (s16)HIWORD (l_param) };

            ScreenToClient (hwnd, &point);
            GetClientRect (hwnd, &client_rect);
            s32 client_w = client_rect.right - client_rect.left;
            s32 client_h = client_rect.bottom - client_rect.top;
            if (client_w > 0 && client_h > 0)
              {
                s32 buf_x = (point.x * state->width) / client_w;
                s32 buf_y = (point.y * state->height) / client_h;

                state->wheel_remainder += GET_WHEEL_DELTA_WPARAM (w_param);
                while (state->wheel_remainder >= WHEEL_DELTA)
                  {
                    platform_event_push (MouseWheelUp, buf_x, buf_y);
                    state->wheel_remainder -= WHEEL_DELTA;
                  }
                while (state->wheel_remainder <= -WHEEL_DELTA)
                  {
                    platform_event_push (MouseWheelDown, buf_x, buf_y);
                    state->wheel_remainder += WHEEL_DELTA;
                  }
              }
          }
        return 0;
      }

    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
      {
        s32 buf_x = 0, buf_y = 0;
        if (platform_state != NULL && platform_state->internal_state != NULL)
          {
            InternalState *state
                = (InternalState *)platform_state->internal_state;
            RECT client_rect;
            GetClientRect (hwnd, &client_rect);
            s32 client_w = client_rect.right - client_rect.left;
            s32 client_h = client_rect.bottom - client_rect.top;
            if (client_w > 0 && client_h > 0)
              {
                s32 mx = (s16)LOWORD (l_param);
                s32 my = (s16)HIWORD (l_param);
                buf_x = (mx * state->width) / client_w;
                buf_y = (my * state->height) / client_h;
              }
          }

        EventType ev;
        if (msg == WM_LBUTTONDOWN)
          {
            SetCapture (hwnd);
            ev = MouseLeftPress;
          }
        else if (msg == WM_LBUTTONUP)
          {
            ReleaseCapture ();
            ev = MouseLeftRelease;
          }
        else if (msg == WM_RBUTTONDOWN)
          ev = MouseRightPress;
        else
          ev = MouseRightRelease;

        platform_event_push (ev, buf_x, buf_y);
        return 0;
      }

    case WM_KILLFOCUS:
      {
        ReleaseCapture ();
        platform_event_push (KeyCtrlRelease, 0, 0);
        platform_event_push (KeyShiftRelease, 0, 0);
        platform_event_push (KeyEscRelease, 0, 0);
        platform_event_push (KeyOneRelease, 0, 0);
        platform_event_push (KeyTwoRelease, 0, 0);
        platform_event_push (KeyThreeRelease, 0, 0);
        platform_event_push (KeyZeroRelease, 0, 0);
        platform_event_push (KeyFourRelease, 0, 0);
        platform_event_push (KeyFiveRelease, 0, 0);
        platform_event_push (KeySixRelease, 0, 0);
        platform_event_push (KeySevenRelease, 0, 0);
        platform_event_push (KeyEightRelease, 0, 0);
        platform_event_push (KeyNineRelease, 0, 0);
        platform_event_push (KeyBackspaceRelease, 0, 0);
        platform_event_push (KeyPRelease, 0, 0);
        platform_event_push (KeyLeftRelease, 0, 0);
        platform_event_push (KeyRightRelease, 0, 0);
        platform_event_push (KeyUpRelease, 0, 0);
        platform_event_push (KeyDownRelease, 0, 0);
        platform_event_push (KeySpaceRelease, 0, 0);
        platform_event_push (KeyFRelease, 0, 0);
        platform_event_push (MouseLeftRelease, 0, 0);
        platform_event_push (MouseRightRelease, 0, 0);
        return 0;
      }

    default:
      break;
    }

  return DefWindowProcA (hwnd, msg, w_param, l_param);
}

void
platform_init (PlatformState *platform_state, const byte *window_name, s32 x,
               s32 y, s32 w, s32 h, byte *image_buffer)
{
  assert (platform_state != NULL);
  assert (w > 0 && h > 0);

  InternalState *state = platform_storage_init (
      platform_state, sizeof (*state), _Alignof (InternalState), 128u * 1024u);
  assert (state != NULL);
  platform_state->internal_state = state;

  win32_init_perf_frequency ();
  win32_enable_dpi_awareness ();

  if (timeBeginPeriod (1) == TIMERR_NOERROR)
    state->time_period_set = true;

  HINSTANCE instance = GetModuleHandleA (NULL);
  const byte *class_name = "VideoReconstructionWindowClass";

  WNDCLASSEXA wc = { 0 };
  wc.cbSize = sizeof (wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  wc.lpfnWndProc = win32_window_proc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorA (NULL, IDC_ARROW);
  wc.lpszClassName = class_name;

  BOOL class_registered = RegisterClassExA (&wc);
  assert (class_registered || GetLastError () == ERROR_CLASS_ALREADY_EXISTS);

  RECT window_rect = { 0, 0, w, h };
  DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
  AdjustWindowRectEx (&window_rect, style, FALSE, 0);

  s32 window_w = window_rect.right - window_rect.left;
  s32 window_h = window_rect.bottom - window_rect.top;

  s32 screen_w = GetSystemMetrics (SM_CXSCREEN);
  s32 screen_h = GetSystemMetrics (SM_CYSCREEN);

  s32 pos_x = (x > 0) ? x : (screen_w - window_w) / 2;
  s32 pos_y = (y > 0) ? y : (screen_h - window_h) / 2;
  if (pos_x < 0)
    pos_x = CW_USEDEFAULT;
  if (pos_y < 0)
    pos_y = CW_USEDEFAULT;

  HWND hwnd = CreateWindowExA (
      0, class_name,
      window_name != NULL ? window_name : "Video Reconstruction", style, pos_x,
      pos_y, window_w, window_h, NULL, NULL, instance, platform_state);
  assert (hwnd != NULL);

  HDC hdc = GetDC (hwnd);
  assert (hdc != NULL);

  SetStretchBltMode (hdc, COLORONCOLOR);

  state->hwnd = hwnd;
  state->windowed_style = style & ~WS_VISIBLE;
  state->windowed_placement.length = sizeof (WINDOWPLACEMENT);
  GetWindowPlacement (hwnd, &state->windowed_placement);
  state->hdc = hdc;
  state->width = w;
  state->height = h;
  state->image_buffer = image_buffer;

  state->bitmap_info.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
  state->bitmap_info.bmiHeader.biWidth = w;
  state->bitmap_info.bmiHeader.biHeight = -h;
  state->bitmap_info.bmiHeader.biPlanes = 1;
  state->bitmap_info.bmiHeader.biBitCount = 32;
  state->bitmap_info.bmiHeader.biCompression = BI_RGB;

  platform_state->internal_state = state;
  platform_state->running = true;

  ShowWindow (hwnd, SW_SHOW);
  UpdateWindow (hwnd);
}

void
platform_shutdown (PlatformState *platform_state)
{
  if (platform_state == NULL || platform_state->internal_state == NULL)
    return;

  InternalState *state = (InternalState *)platform_state->internal_state;

  if (state->hdc != NULL && state->hwnd != NULL)
    {
      ReleaseDC (state->hwnd, state->hdc);
      state->hdc = NULL;
    }

  if (state->hwnd != NULL)
    {
      SetWindowLongPtrA (state->hwnd, GWLP_USERDATA, (LONG_PTR)NULL);
      DestroyWindow (state->hwnd);
      state->hwnd = NULL;
    }

  if (state->time_period_set)
    {
      timeEndPeriod (1);
      state->time_period_set = false;
    }

  platform_storage_release (platform_state);
  platform_state->internal_state = NULL;
  platform_state->running = false;
}

bool
platform_update (PlatformState *platform_state)
{
  if (platform_state == NULL || platform_state->internal_state == NULL)
    return false;

  MSG msg;
  while (PeekMessageA (&msg, NULL, 0, 0, PM_REMOVE))
    {
      if (msg.message == WM_QUIT)
        platform_state->running = false;

      TranslateMessage (&msg);
      DispatchMessageA (&msg);
    }

  platform_dispatch_events ();

  return platform_state->running;
}

void
platform_present (PlatformState *platform_state)
{
  if (platform_state == NULL || !platform_state->running)
    return;

  InternalState *state = (InternalState *)platform_state->internal_state;
  if (state == NULL || state->hdc == NULL || state->image_buffer == NULL)
    return;

  RECT client_rect;
  GetClientRect (state->hwnd, &client_rect);
  s32 client_w = client_rect.right - client_rect.left;
  s32 client_h = client_rect.bottom - client_rect.top;

  StretchDIBits (state->hdc, 0, 0, client_w, client_h, 0, 0, state->width,
                 state->height, state->image_buffer, &state->bitmap_info,
                 DIB_RGB_COLORS, SRCCOPY);
}

ScreenResolution
platform_get_screen_resolution (PlatformState *platform_state)
{
  (void)platform_state;
  ScreenResolution resolution
      = { GetSystemMetrics (SM_CXSCREEN), GetSystemMetrics (SM_CYSCREEN) };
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

  if (fullscreen)
    {
      state->windowed_placement.length = sizeof (WINDOWPLACEMENT);
      GetWindowPlacement (state->hwnd, &state->windowed_placement);
      state->windowed_style
          = (DWORD)GetWindowLongPtrA (state->hwnd, GWL_STYLE);
      HMONITOR monitor
          = MonitorFromWindow (state->hwnd, MONITOR_DEFAULTTONEAREST);
      MONITORINFO info = { 0 };
      info.cbSize = sizeof (info);
      if (!GetMonitorInfoA (monitor, &info))
        return;
      SetWindowLongPtrA (
          state->hwnd, GWL_STYLE,
          (state->windowed_style & ~(WS_OVERLAPPEDWINDOW | WS_VISIBLE))
              | WS_POPUP);
      SetWindowPos (state->hwnd, HWND_TOP, info.rcMonitor.left,
                    info.rcMonitor.top,
                    info.rcMonitor.right - info.rcMonitor.left,
                    info.rcMonitor.bottom - info.rcMonitor.top,
                    SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
  else
    {
      SetWindowLongPtrA (state->hwnd, GWL_STYLE, state->windowed_style);
      SetWindowPlacement (state->hwnd, &state->windowed_placement);
      SetWindowPos (state->hwnd, NULL, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
  state->fullscreen = fullscreen;
}

double
platform_get_time (void)
{
  if (!win32_perf_frequency_initialized)
    win32_init_perf_frequency ();

  LARGE_INTEGER counter;
  QueryPerformanceCounter (&counter);

  return ((double)counter.QuadPart * 1000.0)
         / (double)win32_perf_frequency.QuadPart;
}

void
platform_sleep (f64 ms)
{
  if (ms <= 0.0)
    return;

  if (!win32_perf_frequency_initialized)
    win32_init_perf_frequency ();

  LARGE_INTEGER start, current;
  QueryPerformanceCounter (&start);

  f64 target_counts = (ms * (double)win32_perf_frequency.QuadPart) / 1000.0;

  if (ms > 2.0)
    Sleep ((DWORD)(ms - 1.0));
  else if (ms >= 1.0)
    {
      // Avoid burning a core while waiting for millisecond-scale delays
      Sleep ((DWORD)(ms + 0.5));

      return;
    }

  for (;;)
    {
      QueryPerformanceCounter (&current);
      if ((double)(current.QuadPart - start.QuadPart) >= target_counts)
        break;
      YieldProcessor ();
    }
}

// Returns: 0 => OK
// 1 => wrong path
// 2 => inaccessible
s32
platform_file_exists (byte *filepath)
{
  if (filepath == NULL || filepath[0] == '\0')
    return 1;

  DWORD attrs = GetFileAttributesA (filepath);
  if (attrs == INVALID_FILE_ATTRIBUTES)
    {
      DWORD err = GetLastError ();
      if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND
          || err == ERROR_INVALID_NAME || err == ERROR_BAD_NETPATH)
        return 1;
      else if (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION)
        return 2;
      else
        return 1;
    }

  if (attrs & FILE_ATTRIBUTE_DIRECTORY)
    return 0;

  HANDLE file
      = CreateFileA (filepath, GENERIC_READ,
                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                     NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

  if (file == INVALID_HANDLE_VALUE)
    {
      DWORD err = GetLastError ();
      if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
        return 1;
      else if (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION)
        return 2;
    }
  else
    CloseHandle (file);

  return 0;
}

u64
platform_get_available_memory (void)
{
  MEMORYSTATUSEX memory_status
      = { .dwLength = (DWORD)sizeof (MEMORYSTATUSEX) };

  return GlobalMemoryStatusEx (&memory_status) ? memory_status.ullAvailPhys
                                               : 0;
}

bool
platform_mapped_file_create (PlatformMappedFile *file, const char *path,
                             u64 size)
{
  HANDLE output, mapping;
  LARGE_INTEGER length;
  void *data;

  assert (file != NULL);
  assert (path != NULL);

  if (size > (u64)SIZE_MAX || size > (u64)INT64_MAX)
    return false;

  memset (file, 0, sizeof (*file));
  file->native_file = -1;
  length.QuadPart = (LONGLONG)size;

  output = CreateFileA (path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (output == INVALID_HANDLE_VALUE)
    return false;

  if (size == 0)
    {
      file->native_file = (intptr_t)output;
      return true;
    }

  if (!SetFilePointerEx (output, length, NULL, FILE_BEGIN)
      || !SetEndOfFile (output))
    {
      CloseHandle (output);

      return false;
    }

  mapping = CreateFileMappingA (output, NULL, PAGE_READWRITE,
                                (DWORD)(size >> 32), (DWORD)size, NULL);
  if (mapping == NULL)
    {
      CloseHandle (output);

      return false;
    }

  data = MapViewOfFile (mapping, FILE_MAP_WRITE, 0, 0, (SIZE_T)size);
  if (data == NULL)
    {
      CloseHandle (mapping);
      CloseHandle (output);

      return false;
    }

  file->data = data;
  file->size = size;
  file->native_file = (intptr_t)output;
  file->native_mapping = mapping;

  return true;
}

bool
platform_mapped_file_open_readonly (PlatformMappedFile *file, const char *path)
{
  HANDLE input, mapping;
  LARGE_INTEGER length;
  void *data;

  assert (file != NULL && path != NULL);

  memset (file, 0, sizeof (*file));
  file->native_file = -1;
  input = CreateFileA (path, GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (input == INVALID_HANDLE_VALUE)
    return false;

  if (!GetFileSizeEx (input, &length) || length.QuadPart < 0
      || (u64)length.QuadPart > SIZE_MAX)
    {
      CloseHandle (input);
      return false;
    }

  file->native_file = (intptr_t)input;
  file->size = (u64)length.QuadPart;
  if (file->size == 0)
    return true;

  mapping = CreateFileMappingA (input, NULL, PAGE_READONLY, 0, 0, NULL);
  if (mapping == NULL)
    {
      CloseHandle (input);
      file->native_file = -1;
      file->size = 0;

      return false;
    }

  data = MapViewOfFile (mapping, FILE_MAP_READ, 0, 0, 0);
  if (data == NULL)
    {
      CloseHandle (mapping);
      CloseHandle (input);
      file->native_file = -1;
      file->size = 0;

      return false;
    }

  file->data = data;
  file->native_mapping = mapping;

  return true;
}

void
platform_mapped_file_close (PlatformMappedFile *file)
{
  assert (file != NULL);

  if (file->data != NULL)
    UnmapViewOfFile (file->data);

  if (file->native_mapping != NULL)
    CloseHandle ((HANDLE)file->native_mapping);

  if (file->native_file != -1)
    CloseHandle ((HANDLE)file->native_file);

  memset (file, 0, sizeof (*file));
  file->native_file = -1;
}

void
platform_stop (PlatformState *platform_state)
{
  if (platform_state != NULL)
    platform_state->running = false;
}
