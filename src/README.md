# Build Instructions
This project only uses C, the build system is a separate C file [`nob.c`](nob.c) (check the structure section)

### Requirements:
**Required:**
- A C11 compatible compiler, tested mainly with `gcc` on GNU + Linux, `cl` (a.k.a msvc) on Windows (make sure you are using a 64-bit version)
- `curl` on both platforms to download the modified libraries when needed
- `unzip` on GNU + Linux or PowerShell on Windows to extract the library bundle

**Optional:**
- Python with NumPy, Matplotlib, and IPython for generating the test videos
- An FFmpeg writer with AV1 encoding support for the generation scripts

The modified FFmpeg and dav1d libraries are downloaded from the project's "releases" page on GitHub the first time you build if they are missing

### Building:
There is a sample `project.4coder` file along with sample build scripts on this directory. For now it just binds "F1" to compile the inspector (for x11 on the .sh) and F2 to run for "1080_jellyfin.mp4". It's more of an example than something to actually be used

The first time you compile you will have to generate the build tool, simply run (uses `gcc` by default on GNU + Linux, `cl` on Windows):
`gcc nob.c -o nob` or `cl nob.c`

Now you can compile the project with:
`./nob(.exe) -target TARGET -platform PLATFORM -mode MODE`

The platform libraries are pulled if they are not found. You will be asked if you want to download them now; accept for the project to build

- TARGET: inspector | reconstructor | tests (see below) | test_data (see below)
  | pull (see below)
- PLATFORM (optional, autodetects if not provided): gnu_linux_x11 | gnu_linux_wayland | windows
- MODE (optional, defaults to debug): debug | release

For example, to build the inspector for GNU + Linux with X11 with release optimizations:
`./nob -target inspector -platform gnu_linux_x11 -mode release`

Both GNU + Linux back-ends speak their display protocols directly, so no X11 or Wayland development packages are required

Pulling libs without a specific platform (a.k.a just `-target pull`) will pull for the OS you are using, if you want to specify you can use `pull-windows-libs` or `pull-gnu-linux-libs`

The generated executable will be in the form `TARGET_MODE_PLATFORM(.exe)` in the `build/` directory. Example: `build/inspector_release_gnu_linux_x11` or `build\inspector_debug_windows.exe`.

### Running:
You can run the inspector by passing a video path to the executable:
`build/inspector_...(.exe) -inspect video_path` or `build/inspector_...(.exe) -eport video_path data_file.dat`

### Testing:
Testing can be performed with either a whitelist or a blacklist:
`./build/tests_...(.exe) -enable TESTS_TO_RUN` or `./build/tests_...(.exe) -disable TESTS_TO_EXCLUDE`

**The `flag.h` version in this project is modified so list flags consume consecutive values until the next flag. For example, pass `-enable arena math`. Repeating a list flag is still supported**

**Not providing any option will run all of the tests.**

List of tests (to be expanded):
- arena: alignment, bounds, and release behavior
- dyn_arr: dynamic array tests
- math: macro, numeric helper, and geometry tests
- input: input state tests
- utility: platform serialization and endian helper tests
- renderer: color, rasterization, geometry, and transparency tests
- threading: platform independent multithreading and frame/render pooling tests
- inspector: generated-video export validation, data-view pixel checks, and command input emulation

The generated video fixtures are stored in `test_files/videos/`. Generate them
with `./nob -target test_data`; this runs every script in `test_files/source/`
and moves the generated videos into that directory. The scripts require Python
and their Python dependencies, including Matplotlib, NumPy, IPython, and an
FFmpeg writer with AV1 encoding support.

When building `-target tests`, nob checks for the generated `.mkv` fixtures in
`test_files/videos/`. If any are missing, it names the missing fixture and asks
whether to generate them.
Declining still builds the test executable, but tests that need video fixtures
will not be runnable.

### Hooks
#### Formatting hook
To enable the formatting hook for this clone, run:
```sh
git config core.hooksPath .githooks
```
On GNU + Linux, also make the hook executable with `chmod +x .githooks/pre-commit`. The hook runs the adequate formatting script before the commit, then stages formatter changes to already-staged C and header files

# Structure
This includes the following directories:
1. `decode`, the AV1 decoding pipeline
2. `docs`, information on file and data formats (will have papers and analysis latter)
3. `ds`, the data structures used in the projects
4. `export`, the `-export` mode of the inspector
5. `input`, input system
6. `inspector`, the inspector's main entry point and operations
7. `lib`, third-party code used in the project; the modified Windows libraries are included
8. `math`, the mathematical functions and objects used in the code
1. `platform`, with the platform layers for GNU + Linux (X11 and Wayland) and Windows
3. `renderer`, the source code for the software renderer
7. `test_files/source`, Python scripts that generate deterministic video data
8. `test_files/videos`, generated videos used by video-dependent tests
9. `tests`, unit tests

The following are present in `lib/` (the `.h` files are in there):
- [nob](https://github.com/tsoding/nob.h), the build system (by TSoding)
- [flag](https://github.com/tsoding/flag.h), for parsing the build system arguments (by TSoding)
- [astf](https://github.com/bernardobrust/ASTF-V2), for automated testing (by me)
- "OS_NAME", the modified libraries ([FFmpeg](https://github.com/bernardobrust/FFmpeg/tree/dav1d-mv-integration) and [dav1d](https://github.com/bernardobrust/dav1d/tree/mv-export)) pre-compiled for your OS

### Inspector
The inspector is a tool to visualize compression data of the videos, such as color channels, chroma channels and inter prediction. See more [here](inspector/)

### Reconstructor (later)
The reconstructor is a tool to reconstruct 3d models from video data using computer vision. See more on the ideas file [here](../ideas.md)

# Profiling
In this project we use both `perf` and "Intel VTune Profiler" (check [sources](../sources.md)). Profiling data is not uploaded to GitHub as it's hardware dependent and can be extracted with ease.
