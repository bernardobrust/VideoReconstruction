# AI generated code to produce test fixture

import matplotlib.pyplot as plt
from matplotlib.path import Path
from matplotlib.patches import PathPatch
from matplotlib.transforms import Affine2D
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# Video settings
W, H = 1280, 720
FPS = 30
N_FRAMES = 90          # 3 seconds
OUTPUT = "banana_translation.mkv"

# Banana silhouette in local coordinates.
# First cubic curve: convex outer edge.
# Second cubic curve: concave inner edge.
vertices = [
    (0.00, 0.00),       # left tip
    (0.18, 0.50),       # outer curve control 1
    (0.68, 0.55),       # outer curve control 2
    (1.00, 0.12),       # right tip

    (0.70, 0.32),       # inner curve control 1
    (0.34, 0.20),       # inner curve control 2
    (0.00, 0.00),       # back to left tip
]

codes = [
    Path.MOVETO,
    Path.CURVE4, Path.CURVE4, Path.CURVE4,
    Path.CURVE4, Path.CURVE4, Path.CURVE4,
]

banana_path = Path(vertices, codes)

fig, ax = plt.subplots(figsize=(W / 100, H / 100), dpi=100)
fig.subplots_adjust(0, 0, 1, 1)
ax.set_xlim(0, 1)
ax.set_ylim(0, 1)
ax.set_aspect("equal")
ax.set_facecolor("white")
ax.set_axis_off()
fig.patch.set_facecolor("white")

banana = PathPatch(
    banana_path,
    facecolor="#e8c547",
    edgecolor="none",
)
ax.add_patch(banana)

def update(frame):
    t = frame / (N_FRAMES - 1)

    # Constant-speed horizontal translation.
    x = 0.12 + 0.30 * t
    y = 0.25

    banana.set_transform(
        Affine2D().scale(0.48, 0.90).translate(x, y) + ax.transData
    )
    return (banana,)

writer = FFMpegWriter(
    fps=FPS,
    codec="libaom-av1",
    bitrate=0,
    extra_args=[
        "-crf", "30",
        "-pix_fmt", "yuv420p",
        "-an",
    ],
)

ani = FuncAnimation(
    fig,
    update,
    frames=N_FRAMES,
    interval=1000 / FPS,
    blit=False,
)

ani.save(OUTPUT, writer=writer)
plt.close(fig)

print(f"Saved: {OUTPUT}")
display(Video(OUTPUT, embed=True))
