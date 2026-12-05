# AI generated code to produce test fixture

import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# Video settings
W, H = 1280, 720
FPS = 30
N_FRAMES = 90          # 3 seconds
OUTPUT = "identical_motion.mkv"

SQUARE_SIZE = 0.12
START_X = 0.12
Y_POSITIONS = [0.35, 0.53]
SPEED = 0.22           # normalized canvas units per second

fig, ax = plt.subplots(figsize=(W / 100, H / 100), dpi=100)
fig.subplots_adjust(0, 0, 1, 1)
ax.set_xlim(0, 1)
ax.set_ylim(0, 1)
ax.set_aspect("equal")
ax.set_facecolor("white")
ax.set_axis_off()
fig.patch.set_facecolor("white")

squares = []
for y in Y_POSITIONS:
    square = Rectangle(
        (START_X, y),
        SQUARE_SIZE,
        SQUARE_SIZE,
        facecolor="#2864dc",
        edgecolor="none",
    )
    ax.add_patch(square)
    squares.append(square)

def update(frame):
    t = frame / FPS
    x = START_X + SPEED * t

    for square in squares:
        square.set_x(x)

    return squares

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
