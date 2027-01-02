#include <stdlib.h>
#include <string.h>

#include "platform/macros.h"

#define NOB_IMPLEMENTATION
#include "lib/nob.h"

#define FLAG_IMPLEMENTATION
#include "lib/flag.h"

#define BUILD_DIR "build/"
#define LIBS_DIR "lib/"
#define TEST_VIDEO_DIR "test_files/videos/"

global const byte *const test_data_scripts[] = {
  "banana_simple.py",
  "bouncing_square.py",
  "circle_blurry_translation.py",
  "different_speeds.py",
  "elipsis_spinning.py",
  "identical_motion.py",
  "occluder.py",
  "square_cross_2_var.py",
  "square_gradient_mode.py",
  "square_monotonic_movement.py",
  "square_size_change.py",
  "square_to_triangle.py",
};

global const byte *const test_video_names[] = {
  "banana_translation.mkv",
  "square_bouncing.mkv",
  "blurry_ball_moving_right.mkv",
  "different_speeds.mkv",
  "rotating_ellipse.mkv",
  "identical_motion.mkv",
  "occlusion.mkv",
  "crossing_different_squares.mkv",
  "crossing_identical_squares.mkv",
  "stationary_square_moving_gradient.mkv",
  "square_moving_right.mkv",
  "square_expand_contract.mkv",
  "square_to_triangle.mkv",
};

local bool
test_data_exists (void)
{
  s32 i;
  const s32 video_count = (s32)ARRAY_LEN (test_video_names);
  bool found_all;

  found_all = true;
  for (i = 0; i < video_count; ++i)
    if (!nob_file_exists (
            nob_temp_sprintf ("%s%s", TEST_VIDEO_DIR, test_video_names[i])))
      {
        nob_log (NOB_WARNING, "Missing video fixture: %s%s", TEST_VIDEO_DIR,
                 test_video_names[i]);
        found_all = false;
      }

  return found_all;
}

local bool
move_test_video (const byte *name)
{
  const byte *destination;

  destination = nob_temp_sprintf ("%s%s", TEST_VIDEO_DIR, name);
  if (!nob_file_exists (name))
    {
      nob_log (NOB_WARNING, "Expected generated video %s was not found", name);
      return false;
    }

  return nob_rename (name, destination);
}

local bool
generate_test_data (void)
{
  s32 i;
  const s32 script_count = (s32)ARRAY_LEN (test_data_scripts);
  const s32 video_count = (s32)ARRAY_LEN (test_video_names);
  bool success;

  if (!nob_mkdir_if_not_exists ("test_files/")
      || !nob_mkdir_if_not_exists (TEST_VIDEO_DIR))
    return false;

  // The fixture scripts use NumPy and Matplotlib. Check these once up front
  // so a missing Python package produces one actionable error instead of a
  // cascade of failed scripts and missing-output warnings.
  {
    Nob_Cmd cmd = { 0 };
#ifdef _WIN32
    nob_cmd_append (&cmd, "python", "-c", "import numpy, matplotlib");
#else
    nob_cmd_append (&cmd, "python3", "-c", "import numpy, matplotlib");
#endif
    if (!nob_cmd_run (&cmd))
      {
        nob_log (NOB_ERROR,
                 "Fixture dependencies are missing. Install them with: "
                 "python3 -m pip install -r test_files/requirements.txt");
        nob_cmd_free (cmd);
        return false;
      }
    nob_cmd_free (cmd);
  }

  success = true;
  for (i = 0; i < script_count; ++i)
    {
      Nob_Cmd cmd = { 0 };
      const byte *script_path
          = nob_temp_sprintf ("test_files/source/%s", test_data_scripts[i]);

#ifdef _WIN32
      nob_cmd_append (&cmd, "python", script_path);
#else
      nob_cmd_append (&cmd, "python3", script_path);
#endif
      if (!nob_cmd_run (&cmd))
        {
          nob_log (NOB_WARNING, "Failed to run test data script %s",
                   test_data_scripts[i]);
          nob_cmd_free (cmd);
          return false;
        }
      nob_cmd_free (cmd);
    }

  for (i = 0; i < video_count; ++i)
    if (!move_test_video (test_video_names[i]))
      success = false;

  return success;
}

local void
prompt_for_test_data (void)
{
  s32 response;

  nob_log (NOB_WARNING,
           "Video test files are missing. Some video-dependent tests cannot "
           "run without them.");
  printf ("Generate the test files with Python now? [y/N]: ");
  fflush (stdout);
  response = getchar ();
  if (response == 'y' || response == 'Y')
    (void)generate_test_data ();
}

// Helper functions
local bool
str_eq (const byte *a, const byte *b)
{
  return strcmp (a, b) == 0;
}

local bool
is_linux_platform (const byte *platform)
{
  return str_eq (platform, "gnu_linux_x11")
         || str_eq (platform, "gnu_linux_wayland");
}

local bool
is_windows_platform (const byte *platform)
{
  return str_eq (platform, "windows");
}

local bool
is_msys_shell (void)
{
  return getenv ("MSYSTEM") != NULL;
}

local bool
compiler_supports_sse2 (void)
{
#if defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)               \
    || defined(__SSE2__)
  return true;
#else
  return false;
#endif
}

local const byte *
renderer_avx2_object_path (bool use_msvc)
{
  return use_msvc ? BUILD_DIR "renderer_simd_avx2.obj"
                  : BUILD_DIR "renderer_simd_avx2.o";
}

local bool
compile_renderer_avx2 (bool use_msvc, const byte *mode)
{
  Nob_Cmd cmd = { 0 };

  if (use_msvc)
    {
      nob_cmd_append (&cmd, "cl", "/nologo", "/std:c11", "/c", "/arch:AVX2",
                      "/fp:fast", "/Iplatform", "/Ids", "/Irenderer");

      if (str_eq (mode, "debug"))
        nob_cmd_append (&cmd, "/W4", "/external:W0", "/Zi", "/Od");
      else
        nob_cmd_append (&cmd, "/O2", "/DNDEBUG");

      nob_cmd_append (&cmd, "/Fo:" BUILD_DIR "renderer_simd_avx2.obj",
                      "renderer/renderer_simd_avx2.c");
    }
  else
    {
      nob_cmd_append (&cmd, "gcc", "--std=c11", "-mavx2", "-c",
                      "-ffinite-math-only", "-fno-trapping-math",
                      "-fno-math-errno", "-fstrict-aliasing", "-Iplatform",
                      "-Ids", "-Irenderer");

      if (str_eq (mode, "debug"))
        nob_cmd_append (&cmd, "-Wall", "-Wextra", "-Werror", "-Wpedantic",
                        "-ggdb", "-Og");
      else
        nob_cmd_append (&cmd, "-Ofast", "-DNDEBUG");

      nob_cmd_append (&cmd, "-o", renderer_avx2_object_path (use_msvc),
                      "renderer/renderer_simd_avx2.c");
    }

  return nob_cmd_run (&cmd);
}

local const byte *
detect_platform (void)
{
#ifdef _WIN32
  return "windows";
#else
  // This environment variable is set on Wayland based on my research
  if (getenv ("WAYLAND_DISPLAY") != NULL)
    return "gnu_linux_wayland";
  return "gnu_linux_x11";
#endif
}

#define WINDOWS_MOD_LIBS_URL                                                  \
  "https://github.com/bernardobrust/VideoReconstruction/releases/download/"   \
  "Experiemental-full/windows_mod_libs.zip"

#define LINUX_MOD_LIBS_URL                                                    \
  "https://github.com/bernardobrust/VideoReconstruction/releases/download/"   \
  "Experimental/gnu_linux_mod_libs.zip"

local bool
windows_mod_libs_exist (void)
{
  return nob_file_exists (LIBS_DIR "windows/lib/avcodec.lib")
         && nob_file_exists (LIBS_DIR "windows/lib/avformat.lib")
         && nob_file_exists (LIBS_DIR "windows/lib/avutil.lib")
         && nob_file_exists (LIBS_DIR "windows/lib/swscale.lib")
         && nob_file_exists (LIBS_DIR "windows/lib/libdav1d.a")
         && nob_file_exists (LIBS_DIR "windows/include/libavcodec/avcodec.h")
         && nob_file_exists (LIBS_DIR
                             "windows/include/dav1d/compression_data.h");
}

local bool
pull_windows_mod_libs (void)
{
  const byte *zip_path = BUILD_DIR "windows_mod_libs.zip";

  // If this does not work as expected, check that the macro points to the
  // latest version and that the archive was created correctly
  nob_log (NOB_INFO, "Pulling modified libraries from %s",
           WINDOWS_MOD_LIBS_URL);

  Nob_Cmd cmd = { 0 };
  nob_cmd_append (&cmd, "curl", "-f", "-L", "-o", zip_path,
                  WINDOWS_MOD_LIBS_URL);
  if (!nob_cmd_run (&cmd))
    {
      nob_log (NOB_ERROR, "Failed to download modified libraries from %s",
               WINDOWS_MOD_LIBS_URL);
      nob_cmd_free (cmd);
      nob_delete_file (zip_path);

      return false;
    }
  nob_cmd_free (cmd);

  nob_log (NOB_INFO, "Extracting modified libraries to lib/");
  cmd = (Nob_Cmd){ 0 };
  nob_cmd_append (&cmd, "powershell.exe", "-NoProfile", "-NonInteractive",
                  "-Command",
                  "Expand-Archive -LiteralPath 'build/windows_mod_libs.zip' "
                  "-DestinationPath 'lib' -Force");
  if (!nob_cmd_run (&cmd))
    {
      nob_log (NOB_ERROR, "Failed to extract %s into lib/", zip_path);
      nob_cmd_free (cmd);
      nob_delete_file (zip_path);

      return false;
    }
  nob_cmd_free (cmd);

  nob_delete_file (zip_path);
  if (!windows_mod_libs_exist ())
    {
      nob_log (NOB_ERROR, "Downloaded Windows library bundle is incomplete");
      return false;
    }

  nob_log (NOB_INFO, "Successfully pulled and extracted modified libraries!");
  return true;
}

local bool
linux_mod_libs_exist (void)
{
  return nob_file_exists (LIBS_DIR "gnu_linux/lib/libavcodec.a")
         && nob_file_exists (LIBS_DIR "gnu_linux/lib/libavformat.a")
         && nob_file_exists (LIBS_DIR "gnu_linux/lib/libavutil.a")
         && nob_file_exists (LIBS_DIR "gnu_linux/lib/libswscale.a")
         && nob_file_exists (LIBS_DIR "gnu_linux/lib/libdav1d.a")
         && nob_file_exists (LIBS_DIR "gnu_linux/include/libavcodec/avcodec.h")
         && nob_file_exists (LIBS_DIR
                             "gnu_linux/include/libavutil/motion_vector.h")
         && nob_file_exists (LIBS_DIR "gnu_linux/include/dav1d/dav1d.h")
         && nob_file_exists (LIBS_DIR
                             "gnu_linux/include/dav1d/compression_data.h");
}

local bool
pull_linux_mod_libs (void)
{
  const byte *zip_path = BUILD_DIR "gnu_linux_mod_libs.zip";

  nob_log (NOB_INFO, "Pulling modified libraries from %s", LINUX_MOD_LIBS_URL);

  Nob_Cmd cmd = { 0 };
  nob_cmd_append (&cmd, "curl", "-f", "-L", "-o", zip_path,
                  LINUX_MOD_LIBS_URL);
  if (!nob_cmd_run (&cmd))
    {
      nob_log (NOB_ERROR, "Failed to download modified libraries from %s",
               LINUX_MOD_LIBS_URL);
      nob_cmd_free (cmd);
      if (nob_file_exists (zip_path))
        nob_delete_file (zip_path);
      return false;
    }
  nob_cmd_free (cmd);

  nob_log (NOB_INFO, "Extracting modified libraries to %sgnu_linux/",
           LIBS_DIR);
  cmd = (Nob_Cmd){ 0 };
  nob_cmd_append (&cmd, "unzip", "-o", "-q", zip_path, "-d", LIBS_DIR);
  if (!nob_cmd_run (&cmd))
    {
      nob_log (NOB_ERROR, "Failed to extract %s into %s", zip_path, LIBS_DIR);
      nob_cmd_free (cmd);
      if (nob_file_exists (zip_path))
        nob_delete_file (zip_path);
      return false;
    }
  nob_cmd_free (cmd);

  nob_delete_file (zip_path);
  if (!linux_mod_libs_exist ())
    {
      nob_log (NOB_ERROR, "Downloaded Linux library bundle is incomplete");
      return false;
    }

  nob_log (NOB_INFO, "Successfully pulled and extracted modified libraries!");
  return true;
}

local bool
pull_mod_libs (void)
{
#ifdef _WIN32
  return pull_windows_mod_libs ();
#else
  return pull_linux_mod_libs ();
#endif
}

s32
main (s32 argc, byte **argv)
{
  NOB_GO_REBUILD_URSELF (argc, argv);

  // CLI parsing
  byte **target = flag_str ("target", "", "Target to build");
  byte **platform = flag_str ("platform", "", "Platform to build");
  byte **mode = flag_str ("mode", "", "What kind of binary to generate");

  if (!flag_parse (argc, argv))
    {
      flag_print_error (stderr);
      return EXIT_FAILURE;
    }

  argc = flag_rest_argc ();
  argv = flag_rest_argv ();

  if (str_eq (*target, "test_data"))
    return generate_test_data () ? EXIT_SUCCESS : EXIT_FAILURE;

  // Default values
  if ((*platform)[0] == '\0')
    {
      *platform = (byte *)detect_platform ();
      nob_log (NOB_INFO, "No platform provided; assuming '%s'", *platform);
    }

  if ((*mode)[0] == '\0')
    {
      *mode = "debug";
      nob_log (NOB_INFO, "No mode provided; assuming '%s'", *mode);
    }

  if ((str_eq (*target, "pull") || str_eq (*target, "pull-libs")
       || str_eq (*target, "pull_libs")))
    {
      if (!pull_mod_libs ())
        return EXIT_FAILURE;

      return EXIT_SUCCESS;
    }
  else if (str_eq (*target, "pull-gnu-linux-libs"))
    {
      if (!pull_linux_mod_libs ())
        return EXIT_FAILURE;
      return EXIT_SUCCESS;
    }
  else if (str_eq (*target, "pull-windows-libs"))
    {
      if (!pull_windows_mod_libs ())
        return EXIT_FAILURE;
      return EXIT_SUCCESS;
    }

  // Validation
  bool valid_target = str_eq (*target, "inspector")
                      || str_eq (*target, "reconstructor")
                      || str_eq (*target, "tests");

  if (!valid_target)
    {
      nob_log (NOB_ERROR,
               "Invalid target, use one of "
               "'inspector', 'reconstructor', 'tests' or 'pull_libs'");
      return EXIT_FAILURE;
    }

  bool valid_platform = str_eq (*platform, "gnu_linux_x11")
                        || str_eq (*platform, "gnu_linux_wayland")
                        || str_eq (*platform, "windows");

  if (!valid_platform)
    {
      nob_log (NOB_ERROR, "Invalid platform, use one of "
                          "'gnu_linux_x11', 'gnu_linux_wayland' or 'windows'");
      return EXIT_FAILURE;
    }

  bool valid_mode = str_eq (*mode, "debug") || str_eq (*mode, "release");

  if (!valid_mode)
    {
      nob_log (NOB_ERROR,
               "Invalid build type, use one of 'debug' or 'release'");
      return EXIT_FAILURE;
    }

  if (str_eq (*target, "tests") && !test_data_exists ())
    prompt_for_test_data ();

  if (!nob_mkdir_if_not_exists (BUILD_DIR))
    return EXIT_FAILURE;

  nob_log (INFO, "Building target: %s, for platform: %s", *target, *platform);
  nob_log (INFO, "Build mode: %s", *mode);

  Nob_Cmd compile_cmd = { 0 };
  bool use_msvc = is_windows_platform (*platform) && !is_msys_shell ();

  // Compiler selection
  if (use_msvc)
    nob_cmd_append (&compile_cmd, "cl");
  else
    nob_cmd_append (&compile_cmd, "gcc");

  // Output binary
  byte bin_name[256] = { 0 };

  strcat (bin_name, BUILD_DIR);
  strcat (bin_name, *target);
  strcat (bin_name, "_");
  strcat (bin_name, *mode);
  strcat (bin_name, "_");
  strcat (bin_name, *platform);

  if (is_windows_platform (*platform))
    strcat (bin_name, ".exe");

  // Compiler options
  if (use_msvc)
    {
      nob_cmd_append (&compile_cmd, "/nologo", "/std:c11", "/MP", "/fp:fast",
                      "/Fo:" BUILD_DIR);

      if (str_eq (*mode, "debug"))
        nob_cmd_append (&compile_cmd, "/W4", "/external:W0",
                        "/external:anglebrackets", "/Zi", "/Od");
      else
        nob_cmd_append (&compile_cmd, "/O2", "/GL", "/DNDEBUG");

      // MSVC output executable
      byte output_option[sizeof (bin_name) + 5] = { 0 };
      snprintf (output_option, sizeof (output_option), "/Fe:%s", bin_name);

      nob_cmd_append (&compile_cmd, output_option);
    }
  else
    {
      nob_cmd_append (&compile_cmd, "--std=c11", "-ffinite-math-only",
                      "-fno-trapping-math", "-fno-math-errno",
                      "-fstrict-aliasing");

      if (is_windows_platform (*platform))
        nob_cmd_append (&compile_cmd, "-static");

      if (str_eq (*mode, "debug"))
        {
          if (is_windows_platform (*platform))
            nob_cmd_append (&compile_cmd, "-Wall", "-Wextra", "-Werror",
                            "-ggdb", "-Og");
          else
            nob_cmd_append (&compile_cmd, "-Wall", "-Wextra", "-Werror",
                            "-Wpedantic", "-ggdb", "-Og");
        }
      else
        nob_cmd_append (&compile_cmd, "-Ofast", "-march=native", "-flto",
                        "-DNDEBUG");

      nob_cmd_append (&compile_cmd, "-o", bin_name);
    }

  // Entry point
  byte entry_point[256] = { 0 };
  strcat (entry_point, *target);
  strcat (entry_point, "/main.c");
  nob_cmd_append (&compile_cmd, entry_point);

  if (str_eq (*target, "inspector"))
    nob_cmd_append (&compile_cmd, "inspector/load_config.c",
                    "inspector/operations.c", "inspector/playback.c");
  else if (str_eq (*target, "tests"))
    nob_cmd_append (&compile_cmd, "inspector/operations.c",
                    "inspector/playback.c");

  // Math
  nob_cmd_append (&compile_cmd, "math/basic.c");

  // Data structures
  // Tests include the implementations directly.
  if (str_eq (*target, "tests"))
    {
      nob_cmd_append (&compile_cmd, "tests/dyn_arr.test.c");
      nob_cmd_append (&compile_cmd, "tests/arena.test.c");
      nob_cmd_append (&compile_cmd, "tests/math.test.c");
      nob_cmd_append (&compile_cmd, "tests/input.test.c");
      nob_cmd_append (&compile_cmd, "tests/utility.test.c");
      nob_cmd_append (&compile_cmd, "tests/renderer.test.c");
      nob_cmd_append (&compile_cmd, "tests/threading.test.c");
      nob_cmd_append (&compile_cmd, "tests/inspector.test.c");
    }
  else
    nob_cmd_append (&compile_cmd, "ds/dyn_arr.c", "ds/arena.c");

  // Platform utilities
  nob_cmd_append (&compile_cmd, "platform/utility.c");

  // Platform threading
  if (is_windows_platform (*platform))
    nob_cmd_append (&compile_cmd, "platform/thread_windows.c");
  else
    nob_cmd_append (&compile_cmd, "platform/thread_gnu_linux.c");

  // Platform layer common code
  if (is_linux_platform (*platform))
    nob_cmd_append (&compile_cmd, "platform/platform_gnu_linux.c");

  // Platform layer
  byte platform_layer[256] = { 0 };
  strcat (platform_layer, "platform/platform_");
  strcat (platform_layer, *platform);
  strcat (platform_layer, ".c");
  nob_cmd_append (&compile_cmd, platform_layer);

  // Event dispatcher
  nob_cmd_append (&compile_cmd, "platform/event_dispatcher.c");

  // Input
  nob_cmd_append (&compile_cmd, "input/input.c");

  // Renderer
  nob_cmd_append (&compile_cmd, "renderer/renderer.c");
  if (compiler_supports_sse2 ())
    nob_cmd_append (&compile_cmd, "renderer/renderer_simd.c");
  else
    nob_cmd_append (&compile_cmd, "renderer/renderer_scalar.c");
  nob_cmd_append (&compile_cmd, "renderer/renderer_pool.c",
                  "renderer/motion_vectors.c");

  // Decoder
  nob_cmd_append (&compile_cmd, "decode/decode.c");
  nob_cmd_append (&compile_cmd, "decode/frame_queue.c");

  // Exporter
  if (str_eq (*target, "tests"))
    nob_cmd_append (&compile_cmd, "export/compression_export.c");
  else
    nob_cmd_append (&compile_cmd, "export/export.c",
                    "export/compression_export.c");

  // Includes
  if (use_msvc)
    nob_cmd_append (&compile_cmd, "/Ilib", "/Ids", "/Iplatform", "/Imath",
                    "/Irenderer", "/Iinput", "/Idecode", "/Iinspector",
                    "/Iexport");
  else if (is_windows_platform (*platform))
    nob_cmd_append (&compile_cmd, "-Ilib", "-Ids", "-Iplatform", "-Imath",
                    "-Irenderer", "-Iinput", "-Idecode", "-Iinspector",
                    "-Iexport");
  else
    nob_cmd_append (&compile_cmd, "-Ilib", "-Ids", "-Iplatform", "-Imath",
                    "-Irenderer", "-Iinput", "-Idecode", "-Iinspector",
                    "-Iexport", "-Ilib/gnu_linux/include");

  if (str_eq (*target, "tests") && is_windows_platform (*platform))
    nob_cmd_append (&compile_cmd, use_msvc ? "/Ilib/windows/include"
                                           : "-Ilib/windows/include");

  if (is_windows_platform (*platform))
    {
      // Modified library pulling
      if (!windows_mod_libs_exist ())
        {
          nob_log (NOB_WARNING,
                   "Modified FFmpeg libraries not found in lib/windows/");
          printf ("They can be pulled from: %s\n", WINDOWS_MOD_LIBS_URL);
          printf ("Do you want to download and extract them now? [Y/n]: ");
          fflush (stdout);

          s32 response = getchar ();
          if (response == 'y' || response == 'Y' || response == '\n'
              || response == '\r')
            {
              if (!pull_windows_mod_libs ())
                return EXIT_FAILURE;
            }
          else
            {
              nob_log (NOB_ERROR,
                       "Modified libraries are required to build on Windows");
              return EXIT_FAILURE;
            }
        }

      if (use_msvc)
        {
          nob_cmd_append (&compile_cmd, "/Ilib/windows/include", "/link",
                          "/LIBPATH:lib/windows/lib", "avformat.lib",
                          "avcodec.lib", "swscale.lib", "avutil.lib",
                          "libdav1d.a", "bcrypt.lib", "shell32.lib");

          if (str_eq (*mode, "release"))
            nob_cmd_append (&compile_cmd, "/LTCG");
        }
      else
        {
          nob_cmd_append (
              &compile_cmd, "-Ilib/windows/include",
              "lib/windows/lib/avformat.lib", "lib/windows/lib/avcodec.lib",
              "lib/windows/lib/swscale.lib", "lib/windows/lib/avutil.lib",
              "lib/windows/lib/libdav1d.a", "-lbcrypt", "-lshell32",
              "-luser32", "-lgdi32", "-lwinmm", "-lole32", "-latomic", "-lm");
        }
    }
  else if (!str_eq (*target, "tests"))
    {
      if (!linux_mod_libs_exist ())
        {
          nob_log (NOB_WARNING,
                   "Modified FFmpeg libraries not found in %sgnu_linux/",
                   LIBS_DIR);
          printf ("They can be pulled from: %s\n", LINUX_MOD_LIBS_URL);
          printf ("Do you want to download and extract them now? [Y/n]: ");
          fflush (stdout);

          s32 response = getchar ();
          if (response == 'y' || response == 'Y' || response == '\n'
              || response == '\r')
            {
              if (!pull_linux_mod_libs ())
                return EXIT_FAILURE;
            }
          else
            {
              nob_log (
                  NOB_ERROR,
                  "Modified libraries are required to build on GNU + Linux");
              return EXIT_FAILURE;
            }
        }

      nob_cmd_append (&compile_cmd, "-Llib/gnu_linux/lib", "-lavformat",
                      "-lavcodec", "-ldav1d", "-ldl", "-lswscale", "-lavutil",
                      "-lm", "-latomic", "-pthread");
    }
  else if (str_eq (*target, "tests"))
    nob_cmd_append (&compile_cmd, "-Llib/gnu_linux/lib", "-lavformat",
                    "-lavcodec", "-ldav1d", "-ldl", "-lswscale", "-lavutil",
                    "-lm", "-latomic", "-pthread");
  else if (is_windows_platform (*platform))
    {
      if (use_msvc)
        nob_cmd_append (&compile_cmd, "/link", "user32.lib", "gdi32.lib",
                        "winmm.lib");
      else
        nob_cmd_append (&compile_cmd, "-luser32", "-lgdi32", "-lwinmm", "-lm",
                        "-latomic");
    }
  else
    nob_cmd_append (&compile_cmd, "-lm", "-latomic", "-pthread");

  if (compiler_supports_sse2 ())
    {
      if (!compile_renderer_avx2 (use_msvc, *mode))
        return EXIT_FAILURE;

      nob_cmd_append (&compile_cmd, renderer_avx2_object_path (use_msvc));
    }

  if (!nob_cmd_run (&compile_cmd))
    return EXIT_FAILURE;

  return EXIT_SUCCESS;
}
