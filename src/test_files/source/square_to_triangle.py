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

# Square dimensions
SIDE = 4.0

# Video settings
OUTPUT_FILE = "square_to_triangle.mp4"
FIGURE_SIZE = (6, 6)
DPI = 120

# Animation timing
MORPH_DURATION = 4.0  # Seconds spent morphing
HOLD_DURATION = 1.0   # Seconds holding the final triangle

# -----------------------------
# Geometry
# -----------------------------
# Bottom corners remain fixed.
bottom_left = np.array([-SIDE / 2, -SIDE / 2])
bottom_right = np.array([SIDE / 2, -SIDE / 2])

# The top corners move toward each other.
top_left_start = np.array([-SIDE / 2, SIDE / 2])
top_right_start = np.array([SIDE / 2, SIDE / 2])

# The final triangle's apex is centered above the base.
apex = np.array([0.0, SIDE / 2])

# -----------------------------
# Figure setup
# -----------------------------
fig, ax = plt.subplots(figsize=FIGURE_SIZE)

fig.patch.set_facecolor("white")
ax.set_facecolor("white")

ax.set_xlim(-SIDE, SIDE)
ax.set_ylim(-SIDE, SIDE)
ax.set_aspect("equal")
ax.axis("off")

# Polygon representing the square / triangle
polygon = plt.Polygon(
    [
        bottom_left,
        bottom_right,
        top_right_start,
        top_left_start
    ],
    closed=True,
    facecolor="#4A90E2",
    edgecolor="#1B3A57",
    linewidth=3
)

ax.add_patch(polygon)

# -----------------------------
# Animation
# -----------------------------
def ease_in_out(t):
    """Smooth interpolation from 0 to 1."""
    return 3 * t**2 - 2 * t**3


def update(frame):
    # Time in seconds
    time = frame / FPS

    # Progress of the morph, clamped to [0, 1].
    progress = min(time / MORPH_DURATION, 1.0)

    # Smooth the motion.
    progress = ease_in_out(progress)

    # Move the top corners toward the apex.
    top_left = (
        (1 - progress) * top_left_start
        + progress * apex
    )

    top_right = (
        (1 - progress) * top_right_start
        + progress * apex
    )

    # Update the polygon.
    polygon.set_xy([
        bottom_left,
        bottom_right,
        top_right,
        top_left
    ])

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

OUTPUT_FILE = "square_to_triangle.mkv"

animation.save(
    OUTPUT_FILE,
    writer=writer,
    dpi=DPI
)

plt.close(fig)

# Display the finished video in Colab.
display(Video(OUTPUT_FILE, embed=True))
