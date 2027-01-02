## Notes
- Optimize going back frames beyond cache (maybe study how VLC does it?)
- Optimize frame jumping
- Improve responsiveness on other display sizes
- Improve readmes
- Fix warnings

### Per-file basis
- @IMPROVEMENT, inspector/ - Check if including c files directly in `operations.c` is a good idea
- @FIX, .githooks/ - Formatting hook not working?

## Checklists
### Modified libraries
- [x] Hack libdav1d (and FFmpeg as a consequence) to export compression data:
	- [x] MVs
	- [x] Transforms
	- [x] Intra prediction
	- [x] Reference-frame identity and temporal offset for each MV, including both references for compound prediction
	- [x] Full block partition geometry/tree, including intra-coded blocks without MVs
	- [x] Per-block prediction mode and reference-list indices
	- [x] Frame-level global motion parameters for camera-motion analysis
- [x] Build a sample program to check that, likely a test file
- [x] Change the decoder to use the modified versions of the libs
- [x] MSYS build
- [ ] MSCV library build
- [ ] Linux native library build
- [ ] Github releases builds give compiler + OS (partial, MSYS only)

### Research
We'll add a lot more stuff here as the project advances

- [x] Write a draft for the paper
- [x] Update/Improve the paper
- [x] Define a file format for the data (draft at `docs/export_format.md`)
- [ ] Add the paper (after it gets approved)
- [ ] Start writing in `research/` what comes up as interesting, methodology, etc.

### Build System
- [x] Setup the build system (nob + flag)
- [x] Setup debug build
- [x] Setup release build
- [x] Setup test build
- [x] FFmpeg integration
- [x] Modified library integration for Windows
- [x] Modified library integration for GNU + Linux (I'll likely do this from a native machine to make sure every step works)
- [x] Check the compilation flags of the libraries, optimize as much as possible
- [x] Get testing data (For test fixtures)

### Performance
- [x] Separate threads for rendering and video decoding
- [x] Cache the decoded frames
- [ ] Cache the UI
- [x] Parallelized renderer
- [x] SIMD the renderer
- [ ] Lock-free paralelism (if possible ofc)

### Platform Layer
We won't need audio for this project

- [x] Raw X11 platform Layer
- [x] Raw Wayland platform Layer
- [x] Windows platform layer
- [x] Get screen resolution function
- [x] Full screen support
- [x] OS independent threading
- [ ] Mac platform layer
- [ ] Add support to more bit depths

### Math Library
- [x] Basic utilities (clamp, round, fast operations, etc.)
- [x] Tests for basic utilities

### Data Structures
- [x] Dynamic array
- [x] Dynamic array tests
- [x] Move tests to separate testing file for shared code
- [x] Arena + tests

### Renderer (CPU / software renderer)
Should we test the rendering primitives?

- [x] Open window + set defaults
- [x] Draw rectangle
- [x] Draw triangle
- [x] Draw circle
- [x] Draw rotated rectangle (with angle and with orientation)
- [x] Draw arrow
- [x] Framerate stability on video framerate
- [x] UI
- [x] UI fixed framerate (right now we synchronize to the video's frame rate)
- [x] Draw text (baked font into a `.h` file)
- [x] Draw frame of a video
- [x] Draw transparent rectangle on top of frame (and arrow)
- [x] Scale video resolution to pane dimensions
- [x] Make UI fit well in the window (responsive measures)
- [x] Upscale mv resolution with zoom

### Systems
- [x] Event system (key presses and UI buttons)
- [x] Input system (input struct)
- [x] Add mouse to the input system

### Testing
- [x] Create test fixtures
- [x] Use test videos for testing (check if exported data matches expected)

### Core
- [x] Take the video to use as a parameter of the inspector binary
- [x] Pause
- [x] Slow down and speed up
- [x] Zoom-in and Zoom-out
- [x] Panning
- [x] Hide data overlay
- [x] Restart video
- [x] Scale/downscale video to a given WxH
- [x] Frame information (requires fonts working)
- [x] Render motion vectors on top of the frame
- [x] Render motion vectors per block (a.k.a. highlight the block)
- [x] Modify vector color based on magnitude (better than scaling the arrow)
- [x] More compression data...
- [x] Next and previous frame
- [x] Jump to specific frame/time
- [ ] Video timeline
- [x] Side-by-side frame comparison (basic)
- [x] Frame adjustable comparassion
- [ ] Side-by-side frame mapping (block prediction composition)
- [ ] Block comparassion between frames (split mode)
- [x] Config file with preferences (such as video cache size)
- [x] Export data to file (plaintext)
- [ ] Export and inspect at the same time
- [x] Command pallet
- [x] Inspect motion vector pannel initial data
- [x] Track inspected blocks + report on size change

### Extra
- [ ] Data analysis pipeline
