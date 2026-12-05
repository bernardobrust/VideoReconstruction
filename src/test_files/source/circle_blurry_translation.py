# AI generated code to produce test fixture

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# ============================================================
# Animation settings
# ============================================================

FPS = 30
DURATION = 6
FRAMES = FPS * DURATION

OUTPUT_FILE = "blurry_ball_moving_right.mkv"

WIDTH = 640
HEIGHT = 360
DPI = 100

# ============================================================
# Ball geometry and motion
# ============================================================

RADIUS = 55.0

START_X = 100.0
END_X = 540.0
CENTER_Y = HEIGHT / 2

MOTION_DURATION = 5.0

# Width of the blurred contour, in pixels.
BLUR_WIDTH = 18.0

# ============================================================
# Background and ball colors
# ============================================================

BACKGROUND = np.array([1.0, 1.0, 1.0])

BALL_COLOR = np.array([0.20, 0.45, 0.80])

# ============================================================
# Generate the ball's appearance
# ============================================================

# Pixel coordinates.
y, x = np.mgrid[0:HEIGHT, 0:WIDTH]

def make_ball_image(center_x):
    # Distance from every pixel to the ball's center.
    dx = x - center_x
    dy = y - CENTER_Y

    distance = np.sqrt(dx * dx + dy * dy)

    # --------------------------------------------------------
    # Soft circular boundary
    # --------------------------------------------------------

    # Values near the radius gradually fade into the background.
    alpha = 1.0 / (
        1.0 + np.exp(
            np.clip((distance - RADIUS) / (BLUR_WIDTH / 4.0), -50, 50)
        )
    )

    # --------------------------------------------------------
    # Subtle spherical shading
    # --------------------------------------------------------

    # Slightly brighter at the upper-left, darker at the bottom.
    nx = dx / RADIUS
    ny = dy / RADIUS

    lighting = 0.85 + 0.15 * (-0.6 * nx - 0.8 * ny)

    lighting = np.clip(lighting, 0.65, 1.0)

    ball = BALL_COLOR[None, None, :] * lighting[:, :, None]

    # Blend the ball with the white background.
    image = (
        ball * alpha[:, :, None]
        + BACKGROUND[None, None, :] * (1.0 - alpha[:, :, None])
    )

    return np.clip(image, 0.0, 1.0)


# ============================================================
# Figure setup
# ============================================================

fig, ax = plt.subplots(figsize=(8, 4.5))

fig.patch.set_facecolor("white")
ax.set_facecolor("white")

ax.set_xlim(0, WIDTH)
ax.set_ylim(HEIGHT, 0)
ax.set_aspect("equal")
ax.axis("off")

image = ax.imshow(
    make_ball_image(START_X),
    extent=[0, WIDTH, HEIGHT, 0],
    interpolation="nearest"
)

# ============================================================
# Animation
# ============================================================

def update(frame):
    time = frame / FPS

    # Constant horizontal velocity.
    progress = min(time / MOTION_DURATION, 1.0)

    center_x = START_X + (END_X - START_X) * progress

    image.set_data(make_ball_image(center_x))

    return image,


animation = FuncAnimation(
    fig,
    update,
    frames=FRAMES,
    interval=1000 / FPS,
    blit=True
)

# ============================================================
# Export directly to AV1
# ============================================================

writer = FFMpegWriter(
    fps=FPS,
    codec="libaom-av1",
    bitrate=-1,
    extra_args=[
        "-crf", "30",
        "-b:v", "0",
        "-pix_fmt", "yuv420p",
        "-an"
    ]
)

animation.save(
    OUTPUT_FILE,
    writer=writer,
    dpi=DPI
)

plt.close(fig)

display(Video(OUTPUT_FILE, embed=True))

