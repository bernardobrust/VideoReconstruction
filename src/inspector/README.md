# Video Inspector
The inspector opens a video and displays codec data alongside its frames. It can draw motion vectors over the video and zoom into selected regions

## Research goals
Planned analysis includes motion-vector use in computer vision, luma-based depth cues, feature detection, and comparisons between video and multi-view geometry. Background and references are collected in [`sources.md`](../../sources.md)

## Build and run
Build instructions are in the [project README](../README.md). Run the generated inspector executable with `-inspect` and a video path:
```bash
build/inspector_<mode>_<platform> -inspect path/to/video.mp4
```
The inspector reads `inspector.conf` from the current working directory. Its settings and defaults are documented in [`config_file.md`](../docs/config_file.md)

## Controls
- **Space:** Start or pause playback
- **Left / Right:** Pause and step backward or forward one frame
- **Down / Up:** Decrease or increase playback speed
- **F:** Toggle fullscreen
- **T:** Toggle the data overlay
- **Command palette → Temporal Coherence:** Normalize motion-vector arrows to point toward the future reference (on by default)
- **S:** Toggle split screen
- **1, 2 or left click:** Select pane
- **M:** Toggle mirror mode (actions in one pane mirrored in the other)
- **A:** Adjust the other pane to match the selected pane
- **R:** Go back to beggining of the video
- **Mouse wheel:** Zoom in or out around the cursor
- **Right Mouse Button:** Drag to pan the current zoom
- **Left click on a motion-vector block:** Pause and open block inspection; the inspector follows it across frames and pauses to report and highlight a detected split or merge. Click another visible block to switch selection, or click the pane's `x` to close it
- **Ctrl + P:** Open the command palette and pause playback

In the command palette, use the arrow keys to select a command, **Enter** to run it, and **Esc** or **Ctrl + P** to close the palette. **Jump to Frame** accepts a zero-based frame number from the number row or numeric keypad, **Enter** to jump, or **Esc** to cancel.

| Command | Shortcut |
| --- | --- |
| Restart | R |
| Play or pause | Space |
| Toggle split screen | S |
| Mirror panes | M |
| Align panes | A |
| Toggle motion vectors | T |
| Toggle temporal coherence | Command palette |
| Toggle fullscreen | F |
| Increase playback speed | Up |
| Decrease playback speed | Down |

## Export
Export video data without opening the inspector window by passing the video and destination paths:
```bash
build/inspector_<mode>_<platform> -export path/to/video.mp4 path/to/output.dat
```
The output structure is documented in the [export format](../docs/export_format.md)
