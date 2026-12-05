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

FIGURE_SIZE = (6, 6)
DPI = 120

# ============================================================
# Geometry and motion
# ============================================================

# The squares cross at the center of the frame.
CROSSING_X = 0.0
CENTER_Y = 0.0

# Initial and final horizontal positions of the centers.
START_X = 2.5
END_X = -2.5

# The squares reach the crossing point halfway through.
MOTION_DURATION = 5.0

# ============================================================
# AV1 export settings
# ============================================================

def create_writer():
    return FFMpegWriter(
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


# ============================================================
# Create one animation
# ============================================================

def create_animation(
    output_file,
    side_a,
    side_b,
    color_a,
    color_b
):
    fig, ax = plt.subplots(figsize=FIGURE_SIZE)

    fig.patch.set_facecolor("white")
    ax.set_facecolor("white")

    ax.set_xlim(-3, 3)
    ax.set_ylim(-3, 3)
    ax.set_aspect("equal")
    ax.axis("off")

    # Initial positions.
    half_a = side_a / 2
    half_b = side_b / 2

    square_a = plt.Rectangle(
        (START_X - half_a, CENTER_Y - half_a),
        side_a,
        side_a,
        facecolor=color_a,
        edgecolor="none"
    )

    square_b = plt.Rectangle(
        (END_X - half_b, CENTER_Y - half_b),
        side_b,
        side_b,
        facecolor=color_b,
        edgecolor="none"
    )

    ax.add_patch(square_a)
    ax.add_patch(square_b)

    # --------------------------------------------------------
    # Animation
    # --------------------------------------------------------

    def update(frame):
        time = frame / FPS

        # Constant velocity, with a short stationary hold
        # at the end of the video.
        progress = min(time / MOTION_DURATION, 1.0)

        x_a = START_X + (END_X - START_X) * progress
        x_b = END_X + (START_X - END_X) * progress

        # Update square A.
        square_a.set_xy((
            x_a - half_a,
            CENTER_Y - half_a
        ))

        # Update square B.
        square_b.set_xy((
            x_b - half_b,
            CENTER_Y - half_b
        ))

        return square_a, square_b

    animation = FuncAnimation(
        fig,
        update,
        frames=FRAMES,
        interval=1000 / FPS,
        blit=True
    )

    # --------------------------------------------------------
    # Export
    # --------------------------------------------------------

    animation.save(
        output_file,
        writer=create_writer(),
        dpi=DPI
    )

    plt.close(fig)

    print(f"Created: {output_file}")


# ============================================================
# Variation 1: Different colors and sizes
# ============================================================

create_animation(
    output_file="crossing_different_squares.mkv",
    side_a=1.5,
    side_b=1.0,
    color_a="#4A90E2",
    color_b="#E94B3C"
)

# ============================================================
# Variation 2: Identical squares
# ============================================================

create_animation(
    output_file="crossing_identical_squares.mkv",
    side_a=1.5,
    side_b=1.5,
    color_a="#4A90E2",
    color_b="#4A90E2"
)

# ============================================================
# Display the videos
# ============================================================

display(Video("crossing_different_squares.mkv", embed=True))
display(Video("crossing_identical_squares.mkv", embed=True))
