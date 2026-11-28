#pragma once

#include <stdint.h>

#include "macros.h"
#include "platform.h"

// Pixel buffer and its dimensions
typedef struct
{
  s32 w, h;
  u32 *image_buffer;
} RendererPlex;

enum
{
  RENDERER_FONT_5X7_WIDTH = 5,
  RENDERER_FONT_5X7_HEIGHT = 7,
  RENDERER_FONT_5X7_ADVANCE = 6
};

RendererPlex *init_renderer (Arena *arena, s32 w, s32 h);

// Color packing, blending, and interpolation helpers
u32 rgba (u32 r, u32 g, u32 b, u32 a);
u8 blend_channel (u8 src, u8 dst, u8 alpha);
u32 blend_rgba_pixel (u32 src, u32 dst);
u32 interpolate_color_br (f32 interp_term);

void draw_hline (s32 x0, s32 x1, s32 y, u32 color, RendererPlex *renderer);
// Draw a supported 5x7 glyph at integer scale; unsupported characters assert
void draw_character (char character, s32 x, s32 y, s32 scale, u32 color,
                     RendererPlex *renderer);

// Draw opaque shapes into the renderer's pixel buffer
void draw_triangle (s32 x1, s32 y1, s32 x2, s32 y2, s32 x3, s32 y3, u32 color,
                    RendererPlex *renderer);
void draw_rectangle (s32 x1, s32 y1, s32 x2, s32 y2, u32 color,
                     RendererPlex *renderer);
void draw_circle (s32 cx, s32 cy, s32 r, u32 color, RendererPlex *renderer);
void draw_rotated_rectangle (s32 cx, s32 cy, s32 w, s32 h, f32 theta,
                             u32 color, RendererPlex *renderer);
void draw_rotated_oriented_rectangle (s32 dx1, s32 dy1, s32 dx2, s32 dy2,
                                      s32 width, u32 color,
                                      RendererPlex *renderer);
void draw_arrow (s32 startx, s32 starty, s32 endx, s32 endy, s32 thickness,
                 u32 color, RendererPlex *renderer);

// Draw shapes by blending their color with covered pixels
void draw_triangle_t (s32 x1, s32 y1, s32 x2, s32 y2, s32 x3, s32 y3,
                      u32 color, RendererPlex *renderer);
void draw_rectangle_t (s32 x1, s32 y1, s32 x2, s32 y2, u32 color,
                       RendererPlex *renderer);
void draw_circle_t (s32 cx, s32 cy, s32 r, u32 color, RendererPlex *renderer);
void draw_rotated_rectangle_t (s32 cx, s32 cy, s32 w, s32 h, f32 theta,
                               u32 color, RendererPlex *renderer);
void draw_rotated_oriented_rectangle_t (s32 dx1, s32 dy1, s32 dx2, s32 dy2,
                                        s32 width, u32 color,
                                        RendererPlex *renderer);
void draw_arrow_t (s32 startx, s32 starty, s32 endx, s32 endy, s32 thickness,
                   u32 color, RendererPlex *renderer);

void renderer_present (PlatformState *platform_state, RendererPlex *renderer);
