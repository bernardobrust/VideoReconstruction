# AI generated code to produce test fixture

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation, FFMpegWriter
from IPython.display import Video, display

# -----------------------------
# Animation settings
# -----------------------------
FPS = 30
DURATION = 10
FRAMES = FPS * DURATION

OUTPUT_FILE = "square_bouncing.mkv"

FIGURE_SIZE = (6, 6)
DPI = 120

# -----------------------------
# Geometry and motion
# -----------------------------
SIDE = 1.5

# Frame boundaries.
X_MIN, X_MAX = -3.0, 3.0
Y_MIN, Y_MAX = -3.0, 3.0

# The square's center must stay inside these limits.
HALF = SIDE / 2

LEFT = X_MIN + HALF
RIGHT = X_MAX - HALF
BOTTOM = Y_MIN + HALF
TOP = Y_MAX - HALF

# Initial position of the square's center.
START_X = -1.3
START_Y = 0.8

# Constant velocity in units per second.
VX = 1.1
VY = 0.8

# -----------------------------
# Figure setup
# -----------------------------
fig, ax = plt.subplots(figsize=FIGURE_SIZE)

fig.patch.set_facecolor("white")
ax.set_facecolor("white")

ax.set_xlim(X_MIN, X_MAX)
ax.set_ylim(Y_MIN, Y_MAX)
ax.set_aspect("equal")
ax.axis("off")

vertices = np.array([
    [-HALF, -HALF],
    [ HALF, -HALF],
    [ HALF,  HALF],
    [-HALF,  HALF]
])

polygon = plt.Polygon(
    vertices + np.array([START_X, START_Y]),
    closed=True,
    facecolor="#4A90E2",
    edgecolor="#1B3A57",
    linewidth=3
)

ax.add_patch(polygon)

# -----------------------------
# Motion calculation
# -----------------------------
def reflected_position(start, velocity, time, minimum, maximum):
    """
    Constant-velocity motion with perfectly elastic wall reflections.
    """
    distance = maximum - minimum
    period = 2.0 * distance

    # Unbounded position, wrapped into the reflection period.
    phase = (start - minimum + velocity * time) % period

    # Reflect the position when it passes a boundary.
    if phase <= distance:
        return minimum + phase
    else:
        return maximum - (phase - distance)


# -----------------------------
# Animation
# -----------------------------
def update(frame):
    time = frame / FPS

    x = reflected_position(
        START_X, VX, time, LEFT, RIGHT
    )

    y = reflected_position(
        START_Y, VY, time, BOTTOM, TOP
    )

    # Translate the square.
    polygon.set_xy(vertices + np.array([x, y]))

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

