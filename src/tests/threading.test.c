#define ASTF_STRIP_PREFIX
#include "astf.h"

#include "arena.h"
#include "frame_queue.h"
#include "macros.h"
#include "renderer_pool.h"
#include "thread.h"

#include <assert.h>
#include <string.h>

// Check worker completion, condition signaling, and row-pool synchronization
enum
{
  FRAME_TEST_COUNT = 128,
  FRAME_TEST_CAPACITY = 3,
  POOL_TEST_MAX_ROWS = 20,
  POOL_TEST_WORKERS = 4
};

typedef struct
{
  FrameQueue *queue;
  s32 count;
} FrameQueueTestContext;

local void
frame_queue_test_producer (void *arg)
{
  FrameQueueTestContext *context = arg;

  for (s32 i = 1; i <= context->count; ++i)
    {
      FrameQueueFrame frame;

      bool acquired = frame_queue_acquire_write (context->queue, &frame);
      assert (acquired);

      frame.renderer->image_buffer[0] = (u32)i;
      frame_queue_publish (context->queue, frame);
    }

  frame_queue_finish (context->queue, 1);
}

local void
frame_queue_test_consumer (void *arg)
{
  FrameQueueTestContext *context = arg;

  for (s32 expected = 1; expected <= context->count; ++expected)
    {
      FrameQueueFrame frame;

      bool available = frame_queue_take (context->queue, &frame);
      assert (available);
      assert (frame.renderer->image_buffer[0] == (u32)expected);

      frame_queue_release (context->queue, frame);
    }
}

typedef struct
{
  u32 *pixels;
  s32 width;
} RowsTestContext;

local void
thread_test_entry (void *arg)
{
  s32 *value = arg;

  *value = 42;
}

local void
fill_rows (void *arg, s32 first_row, s32 end_row)
{
  RowsTestContext *context = arg;
  for (s32 y = first_row; y < end_row; ++y)
    for (s32 x = 0; x < context->width; ++x)
      context->pixels[y * context->width + x] = (u32)(y + 1);
}

local void
renderer_pool_test (void)
{
  start_test_suite ("Renderer worker pool: partitioning and repeated runs");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  RendererPool pool, serial_pool;
  renderer_pool_init (&pool, &arena, POOL_TEST_WORKERS);
  renderer_pool_init (&serial_pool, &arena, 0);

  enum
  {
    TEST_WIDTH = 7,
    TEST_ROW_CASES = 5
  };

  const s32 row_counts[TEST_ROW_CASES] = { 1, 2, 3, 19, POOL_TEST_MAX_ROWS };
  u32 pixels[POOL_TEST_MAX_ROWS * TEST_WIDTH] = { 0 };
  u32 serial_pixels[POOL_TEST_MAX_ROWS * TEST_WIDTH] = { 0 };
  RowsTestContext context = { pixels, TEST_WIDTH };
  RowsTestContext serial_context = { serial_pixels, TEST_WIDTH };

  for (s32 test_index = 0; test_index < TEST_ROW_CASES; ++test_index)
    {
      s32 row_count = row_counts[test_index];
      size_t used_bytes = (size_t)row_count * TEST_WIDTH * sizeof (u32);

      memset (pixels, 0, sizeof pixels);
      memset (serial_pixels, 0, sizeof serial_pixels);

      fill_rows (&serial_context, 0, row_count);
      renderer_pool_run_rows (&pool, row_count, fill_rows, &context);

      assert_equal (0, memcmp (serial_pixels, pixels, used_bytes));

      memset (pixels, 0, sizeof pixels);
      renderer_pool_run_rows (&serial_pool, row_count, fill_rows, &context);

      assert_equal (0, memcmp (serial_pixels, pixels, used_bytes));

      for (s32 y = 0; y < row_count; ++y)
        for (s32 x = 0; x < TEST_WIDTH; ++x)
          assert_equal ((u32)(y + 1), pixels[y * TEST_WIDTH + x]);
    }

  renderer_pool_shutdown (&serial_pool);
  renderer_pool_shutdown (&pool);
  arena_release (&arena);

  retrieve_results ();
}

local void
platform_thread_start_and_join_test (void)
{
  start_test_suite ("Platform thread: start, execute, and join");

  PlatformThread thread;
  s32 value = 0;

  platform_thread_start (&thread, thread_test_entry, &value);
  platform_thread_join (&thread);
  assert_equal (42, value);

  retrieve_results ();
}

local void
platform_core_count_test (void)
{
  start_test_suite ("Platform threading: logical core count");

  assert_true (platform_get_logical_core_count () >= 1);

  retrieve_results ();
}

local void
frame_queue_test_order_and_capacity (void)
{
  start_test_suite ("Frame queue: bounded ordered producer and consumer");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  FrameQueue queue;
  frame_queue_init (&queue, &arena, 1, 1, FRAME_TEST_CAPACITY);

  FrameQueueTestContext context = { &queue, FRAME_TEST_COUNT };
  PlatformThread producer, consumer;
  platform_thread_start (&producer, frame_queue_test_producer, &context);
  platform_thread_start (&consumer, frame_queue_test_consumer, &context);

  platform_thread_join (&producer);
  platform_thread_join (&consumer);

  assert_equal (FRAME_TEST_CAPACITY, queue.capacity);
  assert_equal (1, frame_queue_result (&queue));

  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_finish_and_stop (void)
{
  start_test_suite ("Frame queue: finish, drain, and stop states");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  FrameQueue queue;
  FrameQueueFrame frame;
  frame_queue_init (&queue, &arena, 2, 2, 1);

  assert_false (frame_queue_should_stop (&queue));
  assert_true (frame_queue_acquire_write (&queue, &frame));

  frame.renderer->image_buffer[0] = 1234;
  frame_queue_publish (&queue, frame);
  frame_queue_finish (&queue, 1);

  assert_true (frame_queue_take (&queue, &frame));
  assert_equal (1234, frame.renderer->image_buffer[0]);

  frame_queue_release (&queue, frame);
  assert_false (frame_queue_take (&queue, &frame));
  assert_equal (1, frame_queue_result (&queue));
  assert_false (frame_queue_acquire_write (&queue, &frame));

  frame_queue_stop (&queue);
  assert_true (frame_queue_should_stop (&queue));
  assert_false (frame_queue_acquire_write (&queue, &frame));

  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_history_window (void)
{
  start_test_suite ("Frame queue: centered history and forward stepping");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  FrameQueue queue;
  FrameQueueFrame frame;
  frame_queue_init (&queue, &arena, 1, 1, 5);

  for (u32 value = 1; value <= 3; ++value)
    {
      assert_true (frame_queue_acquire_write (&queue, &frame));
      frame.renderer->image_buffer[0] = value;
      frame_queue_set_frame_number (&queue, &frame, value - 1);
      frame_queue_publish (&queue, frame);
      assert_true (frame_queue_take (&queue, &frame));
      frame_queue_release (&queue, frame);
    }

  assert_true (frame_queue_history_move (&queue, -1, &frame));
  assert_equal (2, frame.renderer->image_buffer[0]);
  assert_true (frame.frame_number == 1);
  frame_queue_history_release (&queue, frame);
  assert_true (frame_queue_history_move (&queue, -1, &frame));
  assert_equal (1, frame.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, frame);
  assert_true (frame_queue_history_move (&queue, 1, &frame));
  assert_equal (2, frame.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, frame);
  assert_true (frame_queue_history_move (&queue, 1, &frame));
  assert_equal (3, frame.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, frame);

  for (u32 value = 4; value <= 5; ++value)
    {
      assert_true (frame_queue_acquire_write (&queue, &frame));
      frame.renderer->image_buffer[0] = value;
      frame_queue_set_frame_number (&queue, &frame, value - 1);
      frame_queue_publish (&queue, frame);
    }

  assert_true (frame_queue_take (&queue, &frame));
  assert_equal (4, frame.renderer->image_buffer[0]);
  frame_queue_release (&queue, frame);
  assert_true (frame_queue_history_move (&queue, -1, &frame));
  assert_equal (3, frame.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, frame);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_clear_with_live_frames (void)
{
  start_test_suite ("Frame queue: clear while a consumer owns a frame");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  FrameQueue queue;
  FrameQueueFrame frame;
  frame_queue_init (&queue, &arena, 1, 1, 4);

  assert_true (frame_queue_acquire_write (&queue, &frame));
  frame_queue_publish (&queue, frame);
  assert_true (frame_queue_take (&queue, &frame));
  frame_queue_clear (&queue);
  frame_queue_release (&queue, frame);
  assert_true (frame_queue_acquire_write (&queue, &frame));
  frame_queue_release (&queue, frame);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_seeded_history (void)
{
  start_test_suite ("Frame queue: seek-prefilled history window");

  Arena arena = { 0 };
  arena_init (&arena, 64 * 1024);
  FrameQueue queue;
  FrameQueueFrame frame;
  frame_queue_init (&queue, &arena, 1, 1, 4);

  for (s32 i = 0; i < 2; ++i)
    {
      assert_true (frame_queue_acquire_write (&queue, &frame));
      frame.renderer->image_buffer[0] = i;
      frame_queue_set_frame_number (&queue, &frame, i);
      frame_queue_publish_history (&queue, frame);
    }

  assert_true (frame_queue_acquire_write (&queue, &frame));
  frame.renderer->image_buffer[0] = 2;
  frame_queue_set_frame_number (&queue, &frame, 2);
  frame_queue_publish (&queue, frame);
  assert_true (frame_queue_take (&queue, &frame));
  frame_queue_release (&queue, frame);
  assert_true (frame_queue_history_move (&queue, -1, &frame));
  assert_true (frame.frame_number == 1);
  frame_queue_history_release (&queue, frame);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_shared_cache (void)
{
  Arena arena = { 0 };
  FrameQueue queue;
  FrameQueueFrame frame, found;
  s32 frame_number;

  start_test_suite (
      "Frame queue: shared out-of-order cache and deduplication");

  arena_init (&arena, 64 * 1024);
  frame_queue_init (&queue, &arena, 1, 1, 4);
  frame_queue_prepare_shared_cache (&queue);

  for (s32 i = 0; i < 3; ++i)
    {
      frame_number = i == 0 ? 10 : (i == 1 ? 30 : 20);
      assert_true (frame_queue_acquire_cache_write (&queue, &frame));
      frame.renderer->image_buffer[0] = frame_number;
      frame_queue_set_frame_number (&queue, &frame, frame_number);
      frame_queue_publish_history (&queue, frame);
    }

  assert_equal (3, queue.history_count);
  assert_equal (0, frame_queue_history_find (&queue, 10, &found));
  assert_equal (10, found.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, found);
  assert_equal (0, frame_queue_history_find (&queue, 20, &found));
  assert_equal (20, found.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, found);
  assert_equal (0, frame_queue_history_find (&queue, 30, &found));
  assert_equal (30, found.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, found);
  assert_equal (0, frame_queue_history_select (&queue, 20, &found));
  assert_false (queue.history_pinned[found.index]);
  frame_queue_history_release (&queue, found);

  assert_true (frame_queue_acquire_cache_write (&queue, &frame));
  frame.renderer->image_buffer[0] = 999;
  frame_queue_set_frame_number (&queue, &frame, 20);
  frame_queue_publish_history (&queue, frame);

  assert_equal (3, queue.history_count);
  assert_equal (0, frame_queue_history_find (&queue, 20, &found));
  assert_equal (20, found.renderer->image_buffer[0]);
  frame_queue_history_release (&queue, found);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_shared_cache_transition (void)
{
  start_test_suite (
      "Frame queue: normal consumer release during cache switch");

  Arena arena = { 0 };
  FrameQueue queue;
  FrameQueueFrame frame;
  arena_init (&arena, 64 * 1024);
  frame_queue_init (&queue, &arena, 1, 1, 4);

  assert_true (frame_queue_acquire_write (&queue, &frame));
  frame_queue_set_frame_number (&queue, &frame, 7);
  frame_queue_publish (&queue, frame);
  assert_true (frame_queue_take (&queue, &frame));

  frame_queue_prepare_shared_cache (&queue);
  frame_queue_release (&queue, frame);

  assert_equal (0, queue.history_count);
  assert_false (queue.occupied[frame.index]);
  assert_false (queue.history_pinned[frame.index]);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

local void
frame_queue_test_shared_cache_multiple_readers (void)
{
  start_test_suite ("Frame queue: cache slots stay live for every reader");

  Arena arena = { 0 };
  FrameQueue queue;
  FrameQueueFrame frame, first_reader, second_reader;
  arena_init (&arena, 64 * 1024);
  frame_queue_init (&queue, &arena, 1, 1, 2);
  frame_queue_prepare_shared_cache (&queue);

  assert_true (frame_queue_acquire_cache_write (&queue, &frame));
  frame_queue_set_frame_number (&queue, &frame, 7);
  frame_queue_publish_history (&queue, frame);
  assert_equal (0, frame_queue_history_find (&queue, 7, &first_reader));
  assert_equal (0, frame_queue_history_find (&queue, 7, &second_reader));
  assert_equal (2, queue.history_readers[frame.index]);

  frame_queue_clear (&queue);
  frame_queue_history_release (&queue, first_reader);
  assert_true (queue.occupied[frame.index]);
  assert_equal (1, queue.history_readers[frame.index]);
  frame_queue_history_release (&queue, second_reader);
  assert_false (queue.occupied[frame.index]);

  frame_queue_stop (&queue);
  frame_queue_destroy (&queue);
  arena_release (&arena);

  retrieve_results ();
}

void
threading_all_tests (void)
{
  start_group ("Threading and Pipeline Tests");

  platform_core_count_test ();
  platform_thread_start_and_join_test ();
  frame_queue_test_order_and_capacity ();
  frame_queue_test_finish_and_stop ();
  frame_queue_test_history_window ();
  frame_queue_test_clear_with_live_frames ();
  frame_queue_test_seeded_history ();
  frame_queue_test_shared_cache ();
  frame_queue_test_shared_cache_transition ();
  frame_queue_test_shared_cache_multiple_readers ();
  renderer_pool_test ();

  end_group ();
}
