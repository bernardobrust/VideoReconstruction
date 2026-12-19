# Exported AV1 Compression Data

The exporter writes UTF-8 plaintext with one record per line. Numeric enum values
are the corresponding public values in `dav1d/compression_data.h`; coordinates
and dimensions are coded-picture pixels. Each export starts with:

```text
VIDEO_RECONSTRUCTION_AV1 1
```

Every decoded display frame has a header and ends with `END_FRAME`:

```text
FRAME <index> PTS <pts> SIZE <width> <height> BLOCKS <n> PARTITIONS <n> TRANSFORMS <n> GLOBAL_MOTION <n>
```

Records within a frame are:

```text
GM <logical-ref> <slot> <order-hint> <model-type> <matrix[0..5]>
PART <x> <y> <w> <h> <partition-level> <partition-type> <forced>
BLOCK <x> <y> <w> <h> <partition-type> <partition-level> <flags> <y-mode-or-inter-mode> <uv-mode> <ref0> <ref1> <offset0> <offset1> <mv0x> <mv0y> <mv1x> <mv1y> <y-angle> <uv-angle> <cfl-alpha-u> <cfl-alpha-v> <slot0> <slot1> <order-hint0> <order-hint1> <ref-count> <y-palette-size> <uv-palette-size> <filter-intra-mode> <motion-mode>
TX <plane> <x> <y> <w> <h> <transform-type> <skipped>
PAL <block-x> <block-y> <plane> <count> <palette-values...>
END_FRAME
```

Reference indices are AV1 logical reference-list indices; slots and order hints
identify the referenced picture. Offsets are signed modular order-hint distances
from the current frame; `-32768` marks an unavailable offset when the sequence
has no order hints. Intra blocks use `-1` for reference indices. Block flags
are bitwise values from `Dav1dCompressionBlockFlags`. Intra modes use separate
luma and chroma mode values; the shared value 13 means CFL for chroma and
filter-intra for luma. Transform coordinates and dimensions are in the named
plane's pixel space. `forced` marks partition splits imposed by frame edges
rather than decoded from a partition symbol. Global-motion matrices are the
decoder's AV1 fixed-point parameters. `PAL` lines contain decoded palette values
for the relevant plane.

Frames without compression data still have a frame header with zero counts. The
FFmpeg side-data payload is a versioned, same-process binary structure; this text
format is the portable export intended for inspection and analysis.
