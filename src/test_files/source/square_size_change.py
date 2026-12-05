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

OUTPUT_FILE = "square_expand_contract.mkv"

FIGURE_SIZE = (6, 6)
DPI = 120

# -----------------------------
# Geometry
# -----------------------------
BASE_SIZE = 2.0
MAX_SCALE = 2.0

# Center remains fixed.
CENTER = np.array([0.0, 0.0])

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

half = BASE_SIZE / 2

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

    # Two complete expansion/contraction cycles.
    cycle = (time / 2.0) % 1.0

    # Smoothly transition between minimum and maximum size.
    scale = 1.0 + (MAX_SCALE - 1.0) * (
        0.5 - 0.5 * np.cos(2 * np.pi * cycle)
    )

    # Scale around the fixed center.
    new_vertices = CENTER + (vertices - CENTER) * scale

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

