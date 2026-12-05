# AI generated code to produce test fixture

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation, FFMpegWriter
from matplotlib.colors import LinearSegmentedColormap
from IPython.display import Video, display

# -----------------------------
# Animation settings
# -----------------------------
FPS = 30
DURATION = 10
FRAMES = FPS * DURATION

OUTPUT_FILE = "stationary_square_moving_gradient.mkv"

FIGURE_SIZE = (6, 6)
DPI = 120

# -----------------------------
# Geometry
# -----------------------------
SIDE = 3.0

CENTER_X = 0.0
CENTER_Y = 0.0

# -----------------------------
# Gradient settings
# -----------------------------
GRADIENT_CYCLE_DURATION = 4.0

# Number of gradient repetitions inside the square.
GRADIENT_CYCLES = 2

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

# Fixed square boundaries.
half = SIDE / 2

square = plt.Rectangle(
    (CENTER_X - half, CENTER_Y - half),
    SIDE,
    SIDE,
    facecolor="none",
    edgecolor="#1B3A57",
    linewidth=3
)

ax.add_patch(square)

# -----------------------------
# Gradient image
# -----------------------------
N = 256

# Horizontal gradient: black -> white -> black.
gradient = np.zeros((N, N), dtype=np.float32)

x = np.linspace(0, 2 * np.pi, N, endpoint=False)

# Repeat the gradient horizontally.
gradient[:] = 0.5 + 0.5 * np.cos(GRADIENT_CYCLES * x)[None, :]

# Use a grayscale colormap.
cmap = LinearSegmentedColormap.from_list(
    "grayscale",
    ["black", "white", "black"]
)

image = ax.imshow(
    gradient,
    extent=[
        CENTER_X - half,
        CENTER_X + half,
        CENTER_Y - half,
        CENTER_Y + half
    ],
    origin="lower",
    cmap=cmap,
    vmin=0,
    vmax=1,
    interpolation="nearest"
)

# Clip the gradient to the square.
image.set_clip_path(square)

# -----------------------------
# Animation
# -----------------------------
def update(frame):
    time = frame / FPS

    # Gradient displacement in normalized coordinates.
    progress = (time / GRADIENT_CYCLE_DURATION) % 1.0

    # Circular shift makes the gradient wrap seamlessly.
    shift = int(progress * N)

    shifted = np.roll(gradient, shift, axis=1)

    image.set_data(shifted)

    return image,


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

