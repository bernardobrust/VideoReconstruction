#include "platform.h"

#include "dyn_arr.h"
#include "input.h"

DynArr event_queue;

void
platform_dispatch_events (void)
{
  // Apply queued platform events to the shared input state
  for (s32 i = 0; i < event_queue.len; ++i)
    {
      PlatformEvent ev = *(PlatformEvent *)dyn_arr_get (&event_queue, i);

      switch (ev.type)
        {
        case KeyCtrlPress:
          input_set_key_pressed (CTRL);
          break;
        case KeyCtrlRelease:
          input_set_key_released (CTRL);
          break;
        case KeyShiftPress:
          input_set_key_pressed (SHIFT);
          break;
        case KeyShiftRelease:
          input_set_key_released (SHIFT);
          break;
        case KeyEscPress:
          input_set_key_pressed (ESC);
          break;
        case KeyEscRelease:
          input_set_key_released (ESC);
          break;
        case KeyOnePress:
          input_set_key_pressed (ONE);
          break;
        case KeyOneRelease:
          input_set_key_released (ONE);
          break;
        case KeyTwoPress:
          input_set_key_pressed (TWO);
          break;
        case KeyTwoRelease:
          input_set_key_released (TWO);
          break;
        case KeyThreePress:
          input_set_key_pressed (THREE);
          break;
        case KeyThreeRelease:
          input_set_key_released (THREE);
          break;
        case KeyZeroPress:
          input_set_key_pressed (DIGIT_0);
          break;
        case KeyZeroRelease:
          input_set_key_released (DIGIT_0);
          break;
        case KeyFourPress:
          input_set_key_pressed (DIGIT_4);
          break;
        case KeyFourRelease:
          input_set_key_released (DIGIT_4);
          break;
        case KeyFivePress:
          input_set_key_pressed (DIGIT_5);
          break;
        case KeyFiveRelease:
          input_set_key_released (DIGIT_5);
          break;
        case KeySixPress:
          input_set_key_pressed (DIGIT_6);
          break;
        case KeySixRelease:
          input_set_key_released (DIGIT_6);
          break;
        case KeySevenPress:
          input_set_key_pressed (DIGIT_7);
          break;
        case KeySevenRelease:
          input_set_key_released (DIGIT_7);
          break;
        case KeyEightPress:
          input_set_key_pressed (DIGIT_8);
          break;
        case KeyEightRelease:
          input_set_key_released (DIGIT_8);
          break;
        case KeyNinePress:
          input_set_key_pressed (DIGIT_9);
          break;
        case KeyNineRelease:
          input_set_key_released (DIGIT_9);
          break;
        case KeyBackspacePress:
          input_set_key_pressed (BACKSPACE);
          break;
        case KeyBackspaceRelease:
          input_set_key_released (BACKSPACE);
          break;
        case KeyPPress:
          input_set_key_pressed (P);
          break;
        case KeyPRelease:
          input_set_key_released (P);
          break;
        case KeyEnterPress:
          input_set_key_pressed (ENTER);
          break;
        case KeyEnterRelease:
          input_set_key_released (ENTER);
          break;
        case KeyLeftPress:
          input_set_key_pressed (LEFT);
          break;
        case KeyLeftRelease:
          input_set_key_released (LEFT);
          break;
        case KeyRightPress:
          input_set_key_pressed (RIGHT);
          break;
        case KeyRightRelease:
          input_set_key_released (RIGHT);
          break;
        case KeyUpPress:
          input_set_key_pressed (UP);
          break;
        case KeyUpRelease:
          input_set_key_released (UP);
          break;
        case KeyDownPress:
          input_set_key_pressed (DOWN);
          break;
        case KeyDownRelease:
          input_set_key_released (DOWN);
          break;
        case KeySpacePress:
          input_set_key_pressed (SPACE);
          break;
        case KeySpaceRelease:
          input_set_key_released (SPACE);
          break;
        case KeyFPress:
          input_set_key_pressed (F);
          break;
        case KeyFRelease:
          input_set_key_released (F);
          break;
        case KeyTPress:
          input_set_key_pressed (T);
          break;
        case KeyTRelease:
          input_set_key_released (T);
          break;
        case KeyRPress:
          input_set_key_pressed (R);
          break;
        case KeyRRelease:
          input_set_key_released (R);
          break;
        case KeySPress:
          input_set_key_pressed (S);
          break;
        case KeySRelease:
          input_set_key_released (S);
          break;
        case KeyMPress:
          input_set_key_pressed (M);
          break;
        case KeyMRelease:
          input_set_key_released (M);
          break;
        case KeyAPress:
          input_set_key_pressed (A);
          break;
        case KeyARelease:
          input_set_key_released (A);
          break;
        case MouseMove:
          input_set_mouse_pos (ev.x, ev.y);
          break;
        case MouseWheelUp:
          input_set_mouse_pos (ev.x, ev.y);
          input_add_mouse_wheel_delta (1);
          break;
        case MouseWheelDown:
          input_set_mouse_pos (ev.x, ev.y);
          input_add_mouse_wheel_delta (-1);
          break;
        case MouseLeftPress:
          input_set_mouse_pos (ev.x, ev.y);
          input_set_mouse_button_pressed (MOUSE_LEFT);
          break;
        case MouseLeftRelease:
          input_set_mouse_pos (ev.x, ev.y);
          input_set_mouse_button_released (MOUSE_LEFT);
          break;
        case MouseRightPress:
          input_set_mouse_pos (ev.x, ev.y);
          input_set_mouse_button_pressed (MOUSE_RIGHT);
          break;
        case MouseRightRelease:
          input_set_mouse_pos (ev.x, ev.y);
          input_set_mouse_button_released (MOUSE_RIGHT);
          break;
        }
    }

  // All queued events have been handled, so reset the queue in one operation
  event_queue.len = 0;
}
