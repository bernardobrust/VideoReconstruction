# AI generated code to produce test fixture

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# -----------------------------
# Animation settings
# -----------------------------
FPS = 30
DURATION = 5
FRAMES = FPS * DURATION

OUTPUT_FILE = "square_moving_right.mkv"

FIGURE_SIZE = (6, 6)
DPI = 120

# -----------------------------
# Geometry
# -----------------------------
SIDE = 1.5

START_X = -2.0
END_X = 2.0
Y = 0.0

# Motion duration and final hold.
MOTION_DURATION = 4.0

# -----------------------------
# Figure setup
# -----------------------------
fig, ax = plt.subplots(figsize=FIGURE_SIZE)

fig.patch.set_facecolor("white")
ax.set_facecolor("white")

ax.set_xlim(-3, 3)
ax.set_ylim(-3, 3)
ax.set_aspect("equal")
ax.axis("off")

half = SIDE / 2

vertices = np.array([
    [-half, -half],
    [ half, -half],
    [ half,  half],
    [-half,  half]
])

polygon = plt.Polygon(
    vertices,
    closed=True,
    facecolor="#4A90E2",
    edgecolor="#1B3A57",
    linewidth=3
)

ax.add_patch(polygon)

# -----------------------------
# Animation
# -----------------------------
def update(frame):
    time = frame / FPS

    # Constant velocity from left to right.
    progress = min(time / MOTION_DURATION, 1.0)

    x = START_X + (END_X - START_X) * progress

    # Translate the square without changing its shape.
    new_vertices = vertices + np.array([x, Y])

    polygon.set_xy(new_vertices)

    return polygon,


animation = FuncAnimation(
    fig,
    update,
    frames=FRAMES,
    interval=1000 / FPS,
    blit=True
)

# -----------------------------
# Export directly to AV1
# -----------------------------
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

