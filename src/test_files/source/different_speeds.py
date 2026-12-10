# AI generated code to produce test fixture

import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle
from matplotlib.animation import FuncAnimation, FFMpegWriter

# Video settings
W, H = 1280, 720
FPS = 30
N_FRAMES = 90          # 3 seconds
OUTPUT = "different_speeds.mkv"

# Normalized square size and starting positions
SQUARE_SIZE = 0.10
START_X = 0.08
Y_POSITIONS = [0.30, 0.60]

# Normalized horizontal speeds per second.
# The faster square travels 2.5x as far as the slower one.
SPEEDS = [0.18, 0.45]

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

    for square, y, speed in zip(squares, Y_POSITIONS, SPEEDS):
        x = START_X + speed * t
        square.set_xy((x, y))

    return squares

writer = FFMpegWriter(
    fps=FPS,
    codec="libaom-av1",
    bitrate=0,
    extra_args=[
        "-cpu-used", "8",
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
