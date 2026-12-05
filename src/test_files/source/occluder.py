# AI generated code to produce test fixture

import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# Video settings
W, H = 1280, 720
FPS = 30
N_FRAMES = 120         # 4 seconds
OUTPUT = "occlusion.mkv"

# Object motion
SQUARE_SIZE = 0.12
START_X = 0.08
END_X = 0.80
Y = 0.44

# Occluder
OCCLUDER_X = 0.42
OCCLUDER_Y = 0.25
OCCLUDER_W = 0.16
OCCLUDER_H = 0.50

fig, ax = plt.subplots(figsize=(W / 100, H / 100), dpi=100)
fig.subplots_adjust(0, 0, 1, 1)
ax.set_xlim(0, 1)
ax.set_ylim(0, 1)
ax.set_aspect("equal")
ax.set_facecolor("white")
ax.set_axis_off()
fig.patch.set_facecolor("white")

square = Rectangle(
    (START_X, Y),
    SQUARE_SIZE,
    SQUARE_SIZE,
    facecolor="#2864dc",
    edgecolor="none",
    zorder=1,
)
ax.add_patch(square)

occluder = Rectangle(
    (OCCLUDER_X, OCCLUDER_Y),
    OCCLUDER_W,
    OCCLUDER_H,
    facecolor="#777777",
    edgecolor="none",
    zorder=2,
)
ax.add_patch(occluder)

def update(frame):
    t = frame / (N_FRAMES - 1)
    x = START_X + (END_X - START_X) * t
    square.set_x(x)
    return square, occluder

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
