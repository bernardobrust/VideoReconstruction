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

OUTPUT_FILE = "rotating_ellipse.mkv"

WIDTH = 640
HEIGHT = 360
DPI = 100

# ============================================================
# Ellipse geometry and motion
# ============================================================

CENTER_X = WIDTH / 2
CENTER_Y = HEIGHT / 2

# Ellipse dimensions in pixels.
MAJOR_AXIS = 220
MINOR_AXIS = 90

# One full rotation every 4 seconds.
ROTATION_PERIOD = 4.0
ANGULAR_VELOCITY = 360.0 / ROTATION_PERIOD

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

ellipse = plt.matplotlib.patches.Ellipse(
    (CENTER_X, CENTER_Y),
    width=MAJOR_AXIS,
    height=MINOR_AXIS,
    angle=0,
    facecolor="#4A90E2",
    edgecolor="#1B3A57",
    linewidth=2
)

ax.add_patch(ellipse)

# ============================================================
# Animation
# ============================================================

def update(frame):
    time = frame / FPS

    # Constant angular velocity.
    angle = (ANGULAR_VELOCITY * time) % 360.0

    ellipse.set_angle(angle)

    return ellipse,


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

