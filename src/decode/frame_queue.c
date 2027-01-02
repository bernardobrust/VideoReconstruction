#include "frame_queue.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "basic.h"

// Calculation for required memory for the FrameQueue for arena allocation
u64
frame_queue_memory_required (s32 w, s32 h, s32 capacity)
{
  assert (w > 0 && h > 0 && capacity > 0);
  assert ((u64)w <= UINT64_MAX / (u64)h / sizeof (u32));

  u64 metadata, frame_bytes;

  metadata = 256 + (u64)capacity * sizeof (RendererPlex)
             + (u64)capacity * sizeof (s32) + (u64)capacity * sizeof (bool)
             + (u64)capacity * sizeof (bool) + (u64)capacity * sizeof (s32)
             + (u64)capacity * sizeof (s32)
             + (u64)capacity * sizeof (AVMotionVector *)
             + (u64)capacity * sizeof (FrameQueueBlockRect *)
             + (u64)capacity * sizeof (FrameQueueTransform *)
             + (u64)capacity * sizeof (s64) + (u64)capacity * sizeof (s32) * 6;
  frame_bytes = (u64)w * (u64)h * sizeof (u32);

  assert (metadata <= UINT64_MAX
          && frame_bytes <= (UINT64_MAX - metadata) / (u64)capacity);

  return metadata + (u64)capacity * frame_bytes;
}

// Give the budget in the config file, calculate how much capacity we have
s32
frame_queue_capacity_for_bytes (s32 w, s32 h, u64 byte_budget)
{
  assert (w > 0 && h > 0 && byte_budget > 0);
  assert ((u64)w <= UINT64_MAX / (u64)h / sizeof (u32));

  u64 per_frame, overhead_per_frame, capacity_u64;
  s32 capacity;

  per_frame = (u64)w * (u64)h * sizeof (u32);
  overhead_per_frame
      = sizeof (RendererPlex) + sizeof (s32) * 5 + sizeof (bool) * 2
        + sizeof (AVMotionVector *) + sizeof (FrameQueueBlockRect *)
        + sizeof (FrameQueueTransform *) + sizeof (s32) * 4 + sizeof (s64);

  if (byte_budget <= 256 || per_frame > UINT64_MAX - overhead_per_frame)
    return 1;

  capacity_u64 = (byte_budget - 256) / (per_frame + overhead_per_frame);
  capacity = (s32)MIN (capacity_u64, INT32_MAX);

  return MAX (capacity, 1);
}

void
frame_queue_init (FrameQueue *queue, Arena *arena, s32 w, s32 h, s32 capacity)
{
  assert (queue != NULL && arena != NULL && w > 0 && h > 0 && capacity > 0);

  s32 i;

  memset (queue, 0, sizeof (*queue));

  queue->w = w;
  queue->h = h;
  queue->capacity = capacity;

  // Keep most slots available for history while retaining a small decode lead
  if (capacity == 1)
    {
      queue->future_capacity = 1;
      queue->history_capacity = 1;
    }
  else
    {
      queue->future_capacity = MIN (capacity - 1, MAX (2, capacity / 4));
      queue->history_capacity = capacity - queue->future_capacity;
    }

  queue->history_cursor = -1;
  queue->shared_cache_mode = false;
  queue->generation = 1;
  queue->producer_finished = false;
  queue->terminal_result = 0;
  queue->producer_wakeup = false;
  queue->frames = arena_alloc (arena, (u64)capacity * sizeof (*queue->frames),
                               _Alignof (RendererPlex));
  queue->ready_indices = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->ready_indices), _Alignof (s32));
  queue->history_indices = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->history_indices), _Alignof (s32));
  queue->occupied = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->occupied), _Alignof (bool));
  queue->history_pinned = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->history_pinned), _Alignof (bool));
  queue->history_readers = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->history_readers), _Alignof (s32));
  queue->motion_vectors
      = arena_alloc (arena, (u64)capacity * sizeof (*queue->motion_vectors),
                     _Alignof (AVMotionVector *));
  queue->blocks = arena_alloc (arena, (u64)capacity * sizeof (*queue->blocks),
                               _Alignof (FrameQueueBlockRect *));
  queue->transforms
      = arena_alloc (arena, (u64)capacity * sizeof (*queue->transforms),
                     _Alignof (FrameQueueTransform *));
  queue->frame_numbers = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->frame_numbers), _Alignof (s64));
  queue->motion_vector_counts = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->motion_vector_counts),
      _Alignof (s32));
  queue->motion_vector_capacities = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->motion_vector_capacities),
      _Alignof (s32));
  queue->block_counts = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->block_counts), _Alignof (s32));
  queue->block_capacities
      = arena_alloc (arena, (u64)capacity * sizeof (*queue->block_capacities),
                     _Alignof (s32));
  queue->transform_counts
      = arena_alloc (arena, (u64)capacity * sizeof (*queue->transform_counts),
                     _Alignof (s32));
  queue->transform_capacities = arena_alloc (
      arena, (u64)capacity * sizeof (*queue->transform_capacities),
      _Alignof (s32));

  assert (queue->frames != NULL && queue->ready_indices != NULL
          && queue->history_indices != NULL && queue->occupied != NULL
          && queue->history_pinned != NULL && queue->history_readers != NULL
          && queue->motion_vectors != NULL && queue->frame_numbers != NULL
          && queue->motion_vector_counts != NULL
          && queue->motion_vector_capacities != NULL && queue->blocks != NULL
          && queue->transforms != NULL && queue->transform_counts != NULL
          && queue->transform_capacities != NULL && queue->block_counts != NULL
          && queue->block_capacities != NULL);

  memset (queue->occupied, 0, (u64)capacity * sizeof (*queue->occupied));
  memset (queue->history_pinned, 0,
          (u64)capacity * sizeof (*queue->history_pinned));
  memset (queue->history_readers, 0,
          (u64)capacity * sizeof (*queue->history_readers));
  memset (queue->motion_vectors, 0,
          (u64)capacity * sizeof (*queue->motion_vectors));
  memset (queue->motion_vector_counts, 0,
          (u64)capacity * sizeof (*queue->motion_vector_counts));
  memset (queue->motion_vector_capacities, 0,
          (u64)capacity * sizeof (*queue->motion_vector_capacities));
  memset (queue->blocks, 0, (u64)capacity * sizeof (*queue->blocks));
  memset (queue->transforms, 0, (u64)capacity * sizeof (*queue->transforms));
  memset (queue->transform_counts, 0,
          (u64)capacity * sizeof (*queue->transform_counts));
  memset (queue->transform_capacities, 0,
          (u64)capacity * sizeof (*queue->transform_capacities));
  memset (queue->block_counts, 0,
          (u64)capacity * sizeof (*queue->block_counts));
  memset (queue->block_capacities, 0,
          (u64)capacity * sizeof (*queue->block_capacities));

  for (i = 0; i < capacity; ++i)
    {
      queue->frames[i].w = w;
      queue->frames[i].h = h;
      queue->frames[i].image_buffer
          = arena_alloc (arena, (u64)w * h * sizeof (u32), _Alignof (u32));

      assert (queue->frames[i].image_buffer != NULL);
    }

  platform_mutex_init (&queue->mutex);
  platform_condition_init (&queue->frame_ready);
  platform_condition_init (&queue->slot_available);
}

void
frame_queue_destroy (FrameQueue *queue)
{
  assert (queue != NULL);

  s32 i;

  // Call only after the decoder and consumer threads have stopped
  for (i = 0; i < queue->capacity; ++i)
    {
      free (queue->motion_vectors[i]);
      free (queue->blocks[i]);
      free (queue->transforms[i]);
    }

  platform_condition_destroy (&queue->slot_available);
  platform_condition_destroy (&queue->frame_ready);
  platform_mutex_destroy (&queue->mutex);
}

// The queue is a circular data structure in practice
local bool
frame_queue_evict_oldest_history (FrameQueue *queue)
{
  s32 index;

  if (queue->history_count == 0)
    return false;

  index = queue->history_indices[queue->history_head];
  if ((!queue->shared_cache_mode && queue->history_pinned[index])
      || queue->history_readers[index] > 0)
    return false;

  queue->occupied[index] = false;
  queue->history_head = (queue->history_head + 1) % queue->capacity;
  --queue->history_count;

  if (queue->history_cursor > 0)
    --queue->history_cursor;
  else if (queue->history_count == 0)
    queue->history_cursor = -1;

  return true;
}

// Threading function for write
local bool
frame_queue_acquire_write_internal (FrameQueue *queue, FrameQueueFrame *frame,
                                    bool shared_cache)
{
  s32 i;

  assert (queue != NULL && frame != NULL);
  platform_mutex_lock (&queue->mutex);
  for (;;)
    {
      if (queue->stopped || (!shared_cache && queue->producer_finished))
        {
          platform_mutex_unlock (&queue->mutex);
          return false;
        }

      if (!shared_cache && queue->producer_wakeup)
        {
          queue->producer_wakeup = false;
          platform_mutex_unlock (&queue->mutex);
          return false;
        }

      if (!shared_cache && queue->ready_count >= queue->future_capacity)
        {
          platform_condition_wait (&queue->slot_available, &queue->mutex);
          continue;
        }

      for (i = 0; i < queue->capacity; ++i)
        {
          if (!queue->occupied[i])
            {
              // The occupied flag reserves this slot until the consumer
              // returns it. The producer may now write without holding the
              // queue mutex
              queue->occupied[i] = true;
              queue->history_pinned[i] = false;
              queue->history_readers[i] = 0;
              frame->index = i;
              frame->renderer = &queue->frames[i];
              frame->motion_vectors = queue->motion_vectors[i];
              frame->motion_vector_count = 0;
              frame->blocks = queue->blocks[i];
              frame->block_count = 0;
              frame->transforms = queue->transforms[i];
              frame->transform_count = 0;
              frame->was_taken = false;
              frame->from_history = false;
              frame->frame_number = -1;
              frame->generation = queue->generation;
              queue->motion_vector_counts[i] = 0;
              queue->block_counts[i] = 0;
              queue->transform_counts[i] = 0;

              platform_mutex_unlock (&queue->mutex);
              return true;
            }
        }

      if (frame_queue_evict_oldest_history (queue))
        continue;

      platform_condition_wait (&queue->slot_available, &queue->mutex);
    }
}

bool
frame_queue_acquire_write (FrameQueue *queue, FrameQueueFrame *frame)
{
  return frame_queue_acquire_write_internal (queue, frame, false);
}

bool
frame_queue_acquire_cache_write (FrameQueue *queue, FrameQueueFrame *frame)
{
  return frame_queue_acquire_write_internal (queue, frame, true);
}

void
frame_queue_prepare_shared_cache (FrameQueue *queue)
{
  assert (queue != NULL);

  s32 i, index;

  platform_mutex_lock (&queue->mutex);

  for (i = 0; i < queue->ready_count; ++i)
    {
      index = queue->ready_indices[(queue->ready_head + i) % queue->capacity];
      queue->occupied[index] = false;
    }

  queue->ready_head = 0;
  queue->ready_count = 0;

  if (queue->history_cursor >= 0)
    {
      index
          = queue
                ->history_indices[(queue->history_head + queue->history_cursor)
                                  % queue->capacity];
      queue->history_pinned[index] = false;
    }

  queue->history_cursor = -1;
  queue->history_capacity = queue->capacity;
  queue->shared_cache_mode = true;
  queue->producer_finished = false;
  queue->terminal_result = 0;
  queue->producer_wakeup = false;
  platform_condition_broadcast (&queue->slot_available);
  platform_condition_broadcast (&queue->frame_ready);

  platform_mutex_unlock (&queue->mutex);
}

void
frame_queue_set_frame_number (FrameQueue *queue, FrameQueueFrame *frame,
                              s64 frame_number)
{
  assert (queue != NULL && frame != NULL && frame_number >= 0);
  assert (frame->index >= 0 && frame->index < queue->capacity);

  queue->frame_numbers[frame->index] = frame_number;
  frame->frame_number = frame_number;
}

void
frame_queue_clear (FrameQueue *queue)
{
  assert (queue != NULL);

  s32 i, index;

  platform_mutex_lock (&queue->mutex);

  // Preserve slots currently read by the consumer, their old generation makes
  // their release discard them instead of adding stale frames to history
  for (i = 0; i < queue->ready_count; ++i)
    {
      index = queue->ready_indices[(queue->ready_head + i) % queue->capacity];
      queue->occupied[index] = false;
    }

  for (i = 0; i < queue->history_count; ++i)
    {
      index
          = queue
                ->history_indices[(queue->history_head + i) % queue->capacity];
      if (queue->history_readers[index] == 0)
        {
          queue->occupied[index] = false;
          queue->history_pinned[index] = false;
        }
    }

  ++queue->generation;
  queue->ready_head = 0;
  queue->ready_count = 0;
  queue->history_head = 0;
  queue->history_count = 0;
  queue->history_cursor = -1;
  queue->history_capacity
      = queue->capacity == 1 ? 1 : queue->capacity - queue->future_capacity;
  queue->shared_cache_mode = false;
  queue->producer_finished = false;
  queue->terminal_result = 0;
  queue->producer_wakeup = false;
  platform_condition_broadcast (&queue->slot_available);

  platform_mutex_unlock (&queue->mutex);
}

// Unlock + broadcast as avaliable
void
frame_queue_wake_producer (FrameQueue *queue)
{
  assert (queue != NULL);

  platform_mutex_lock (&queue->mutex);

  queue->producer_wakeup = true;
  platform_condition_broadcast (&queue->slot_available);

  platform_mutex_unlock (&queue->mutex);
}

void
frame_queue_copy_motion_vectors (FrameQueue *queue, FrameQueueFrame *frame,
                                 const AVMotionVector *motion_vectors,
                                 s32 count)
{
  assert (queue != NULL && frame != NULL && frame->index >= 0
          && frame->index < queue->capacity
          && (motion_vectors != NULL || count == 0) && count >= 0);
  // Frame slot needs to be reserved
  assert (queue->occupied[frame->index]);

  AVMotionVector *resized;

  if (count > queue->motion_vector_capacities[frame->index])
    {
      // Grow
      resized = realloc (queue->motion_vectors[frame->index],
                         (u64)count * sizeof (*resized));

      assert (resized != NULL);

      queue->motion_vectors[frame->index] = resized;
      queue->motion_vector_capacities[frame->index] = count;
    }

  // Now we copy
  if (count > 0)
    memcpy (queue->motion_vectors[frame->index], motion_vectors,
            (u64)count * sizeof (*motion_vectors));

  // Update metadata
  queue->motion_vector_counts[frame->index] = count;
  frame->motion_vectors = queue->motion_vectors[frame->index];
  frame->motion_vector_count = count;
}

void
frame_queue_copy_compression_data (FrameQueue *queue, FrameQueueFrame *frame,
                                   const u8 *data, u64 size)
{
  Dav1dCompressionData header;
  const Dav1dCompressionBlock *blocks;
  const Dav1dCompressionTransform *transforms;
  FrameQueueBlockRect *resized_blocks;
  FrameQueueTransform *resized_transforms;
  s32 block_count, transform_count, i;

  assert (queue != NULL && frame != NULL && frame->index >= 0
          && frame->index < queue->capacity && (data != NULL || size == 0));
  assert (queue->occupied[frame->index]);

  block_count = 0;
  transform_count = 0;
  blocks = NULL;
  transforms = NULL;
  if (data != NULL && size >= sizeof (header))
    {
      memcpy (&header, data, sizeof (header));
      if (header.version == DAV1D_COMPRESSION_DATA_VERSION
          && header.total_size <= size && header.total_size >= sizeof (header)
          && header.n_blocks <= INT32_MAX && header.n_transforms <= INT32_MAX
          && (header.n_blocks == 0
              || (header.blocks_offset >= sizeof (header)
                  && header.blocks_offset <= header.total_size
                  && (u64)header.n_blocks
                         <= (header.total_size - header.blocks_offset)
                                / sizeof (*blocks)))
          && (header.n_transforms == 0
              || (header.transforms_offset >= sizeof (header)
                  && header.transforms_offset <= header.total_size
                  && (u64)header.n_transforms
                         <= (header.total_size - header.transforms_offset)
                                / sizeof (*transforms))))
        {
          block_count = (s32)header.n_blocks;
          transform_count = (s32)header.n_transforms;
          if (block_count > 0)
            blocks
                = (const Dav1dCompressionBlock *)(data + header.blocks_offset);
          if (transform_count > 0)
            transforms = (const Dav1dCompressionTransform
                              *)(data + header.transforms_offset);
        }
    }

  if (block_count > queue->block_capacities[frame->index])
    {
      resized_blocks = realloc (queue->blocks[frame->index],
                                (u64)block_count * sizeof (*resized_blocks));
      assert (resized_blocks != NULL);
      queue->blocks[frame->index] = resized_blocks;
      queue->block_capacities[frame->index] = block_count;
    }
  for (i = 0; i < block_count; ++i)
    queue->blocks[frame->index][i] = (FrameQueueBlockRect){
      blocks[i].x,
      blocks[i].y,
      blocks[i].w,
      blocks[i].h,
      blocks[i].flags,
      { blocks[i].prediction_mode[0], blocks[i].prediction_mode[1] },
      blocks[i].partition,
      blocks[i].partition_level,
      { blocks[i].reference[0], blocks[i].reference[1] },
      { blocks[i].temporal_offset[0], blocks[i].temporal_offset[1] },
      { blocks[i].reference_slot[0], blocks[i].reference_slot[1] },
      blocks[i].n_references
    };

  if (transform_count > queue->transform_capacities[frame->index])
    {
      resized_transforms
          = realloc (queue->transforms[frame->index],
                     (u64)transform_count * sizeof (*resized_transforms));
      assert (resized_transforms != NULL);
      queue->transforms[frame->index] = resized_transforms;
      queue->transform_capacities[frame->index] = transform_count;
    }
  if (transform_count > 0)
    memcpy (queue->transforms[frame->index], transforms,
            (u64)transform_count * sizeof (*transforms));

  queue->block_counts[frame->index] = block_count;
  queue->transform_counts[frame->index] = transform_count;
  frame->blocks = queue->blocks[frame->index];
  frame->block_count = block_count;
  frame->transforms = queue->transforms[frame->index];
  frame->transform_count = transform_count;
}

void
frame_queue_publish (FrameQueue *queue, FrameQueueFrame frame)
{
  assert (queue != NULL && frame.index >= 0 && frame.index < queue->capacity);

  s32 tail;
  bool shared_cache;

  platform_mutex_lock (&queue->mutex);

  // Lock/unlock publishes the producer's completed pixel writes to the
  // consumer, which takes this same mutex before it can see the slot index
  assert (queue->occupied[frame.index]);

  shared_cache = queue->shared_cache_mode;
  if (shared_cache)
    {
      platform_mutex_unlock (&queue->mutex);
      frame_queue_publish_history (queue, frame);

      return;
    }

  assert (queue->ready_count < queue->capacity);

  tail = (queue->ready_head + queue->ready_count) % queue->capacity;
  queue->ready_indices[tail] = frame.index;
  ++queue->ready_count;

  platform_condition_signal (&queue->frame_ready);
  platform_mutex_unlock (&queue->mutex);
}

void
frame_queue_publish_history (FrameQueue *queue, FrameQueueFrame frame)
{
  assert (queue != NULL && frame.index >= 0 && frame.index < queue->capacity);

  s32 i, index, tail;

  platform_mutex_lock (&queue->mutex);

  assert (queue->occupied[frame.index]);
  if (frame.generation != queue->generation)
    {
      queue->occupied[frame.index] = false;
      platform_condition_broadcast (&queue->slot_available);
      platform_mutex_unlock (&queue->mutex);
      return;
    }

  if (queue->shared_cache_mode)
    for (i = 0; i < queue->ready_count; ++i)
      {
        index
            = queue->ready_indices[(queue->ready_head + i) % queue->capacity];

        if (queue->frame_numbers[index] == frame.frame_number)
          {
            queue->occupied[frame.index] = false;
            platform_condition_broadcast (&queue->slot_available);

            platform_mutex_unlock (&queue->mutex);
            return;
          }
      }

  if (queue->shared_cache_mode)
    for (i = 0; i < queue->history_count; ++i)
      {
        index = queue->history_indices[(queue->history_head + i)
                                       % queue->capacity];

        if (queue->frame_numbers[index] == frame.frame_number)
          {
            queue->occupied[frame.index] = false;
            platform_condition_broadcast (&queue->slot_available);

            platform_mutex_unlock (&queue->mutex);
            return;
          }
      }

  if (queue->history_count == queue->history_capacity)
    {
      if (!frame_queue_evict_oldest_history (queue))
        {
          queue->occupied[frame.index] = false;
          platform_condition_broadcast (&queue->slot_available);

          platform_mutex_unlock (&queue->mutex);
          return;
        }
    }

  tail = (queue->history_head + queue->history_count) % queue->capacity;
  queue->history_indices[tail] = frame.index;
  ++queue->history_count;
  queue->history_pinned[frame.index] = false;
  queue->history_readers[frame.index] = 0;

  platform_mutex_unlock (&queue->mutex);
}

bool
frame_queue_take (FrameQueue *queue, FrameQueueFrame *frame)
{
  assert (queue != NULL && frame != NULL);

  platform_mutex_lock (&queue->mutex);

  while (queue->ready_count == 0 && !queue->producer_finished
         && !queue->stopped && !queue->shared_cache_mode)
    platform_condition_wait (&queue->frame_ready, &queue->mutex);

  if (queue->ready_count == 0)
    {
      platform_mutex_unlock (&queue->mutex);
      return false;
    }

  // Ownership transfers to the consumer, but the slot remains occupied until
  // frame_queue_release, preventing the decoder from overwriting a live frame
  frame->index = queue->ready_indices[queue->ready_head];
  frame->renderer = &queue->frames[frame->index];
  frame->motion_vectors = queue->motion_vectors[frame->index];
  frame->motion_vector_count = queue->motion_vector_counts[frame->index];
  frame->blocks = queue->blocks[frame->index];
  frame->block_count = queue->block_counts[frame->index];
  frame->transforms = queue->transforms[frame->index];
  frame->transform_count = queue->transform_counts[frame->index];
  frame->frame_number = queue->frame_numbers[frame->index];
  frame->generation = queue->generation;
  frame->was_taken = true;
  frame->from_history = false;
  queue->ready_head = (queue->ready_head + 1) % queue->capacity;
  --queue->ready_count;

  platform_condition_signal (&queue->slot_available);
  platform_mutex_unlock (&queue->mutex);
  return true;
}

void
frame_queue_release (FrameQueue *queue, FrameQueueFrame frame)
{
  assert (queue != NULL && frame.index >= 0 && frame.index < queue->capacity);

  s32 tail;

  platform_mutex_lock (&queue->mutex);

  // The decoder cannot reserve this slot again until this release is visible
  // under the queue mutex, so it cannot overwrite pixels still being read
  assert (queue->occupied[frame.index]);
  if (frame.was_taken)
    {
      if (frame.generation != queue->generation)
        {
          queue->occupied[frame.index] = false;

          platform_condition_signal (&queue->slot_available);
          platform_mutex_unlock (&queue->mutex);
          return;
        }

      // A normal consumer may finish a frame after split-screen switches the
      // queue to shared-cache mode. Do not pin that transitional frame: split
      // decoders can populate it again if either pane needs it
      if (queue->shared_cache_mode)
        {
          queue->occupied[frame.index] = false;

          platform_condition_signal (&queue->slot_available);
          platform_mutex_unlock (&queue->mutex);
          return;
        }

      if (queue->history_cursor >= 0)
        {
          s32 current_index;

          current_index = queue->history_indices[(queue->history_head
                                                  + queue->history_cursor)
                                                 % queue->capacity];
          queue->history_pinned[current_index] = false;
        }
      if (queue->history_count == queue->history_capacity)
        assert (frame_queue_evict_oldest_history (queue));

      tail = (queue->history_head + queue->history_count) % queue->capacity;
      queue->history_indices[tail] = frame.index;
      ++queue->history_count;
      queue->history_cursor = queue->history_count - 1;
      queue->history_pinned[frame.index] = true;
    }
  else
    queue->occupied[frame.index] = false;

  platform_condition_signal (&queue->slot_available);
  platform_mutex_unlock (&queue->mutex);
}

// Sliding window for the queue
bool
frame_queue_history_move (FrameQueue *queue, s32 direction,
                          FrameQueueFrame *frame)
{
  assert (queue != NULL && frame != NULL
          && (direction == -1 || direction == 1));

  s32 next_cursor, index;

  platform_mutex_lock (&queue->mutex);

  next_cursor = queue->history_cursor + direction;
  if (next_cursor < 0 || next_cursor >= queue->history_count)
    {
      platform_mutex_unlock (&queue->mutex);
      return false;
    }

  index = queue->history_indices[(queue->history_head + next_cursor)
                                 % queue->capacity];
  if (queue->history_cursor >= 0)
    {
      s32 previous_index;

      previous_index
          = queue
                ->history_indices[(queue->history_head + queue->history_cursor)
                                  % queue->capacity];
      queue->history_pinned[previous_index] = false;
    }

  queue->history_cursor = next_cursor;
  queue->history_pinned[index] = !queue->shared_cache_mode;
  frame->index = index;
  frame->renderer = &queue->frames[index];
  frame->motion_vectors = queue->motion_vectors[index];
  frame->motion_vector_count = queue->motion_vector_counts[index];
  frame->blocks = queue->blocks[index];
  frame->block_count = queue->block_counts[index];
  frame->transforms = queue->transforms[index];
  frame->transform_count = queue->transform_counts[index];
  frame->frame_number = queue->frame_numbers[index];
  frame->generation = queue->generation;
  frame->was_taken = false;
  frame->from_history = true;
  assert (queue->history_readers[index] < INT32_MAX);
  ++queue->history_readers[index];

  platform_mutex_unlock (&queue->mutex);
  return true;
}

local s32
frame_queue_history_access (FrameQueue *queue, s64 frame_number,
                            FrameQueueFrame *frame, bool select_cursor)
{
  s32 i, index, result;
  s64 oldest_frame_number, newest_frame_number;

  assert (queue != NULL && frame != NULL && frame_number >= 0);

  result = 1;
  platform_mutex_lock (&queue->mutex);

  if (queue->history_count > 0)
    {
      index = queue->history_indices[queue->history_head];
      oldest_frame_number = queue->frame_numbers[index];
      newest_frame_number = oldest_frame_number;

      for (i = 0; i < queue->history_count; ++i)
        {
          index = queue->history_indices[(queue->history_head + i)
                                         % queue->capacity];
          oldest_frame_number
              = MIN (oldest_frame_number, queue->frame_numbers[index]);
          newest_frame_number
              = MAX (newest_frame_number, queue->frame_numbers[index]);

          if (queue->frame_numbers[index] == frame_number)
            {
              if (select_cursor && queue->history_cursor >= 0)
                {
                  s32 previous_index;

                  previous_index
                      = queue->history_indices[(queue->history_head
                                                + queue->history_cursor)
                                               % queue->capacity];
                  queue->history_pinned[previous_index] = false;
                }

              if (select_cursor)
                {
                  queue->history_cursor = i;
                  queue->history_pinned[index] = !queue->shared_cache_mode;
                }

              assert (queue->history_readers[index] < INT32_MAX);
              ++queue->history_readers[index];
              frame->index = index;
              frame->renderer = &queue->frames[index];
              frame->motion_vectors = queue->motion_vectors[index];
              frame->motion_vector_count = queue->motion_vector_counts[index];
              frame->blocks = queue->blocks[index];
              frame->block_count = queue->block_counts[index];
              frame->transforms = queue->transforms[index];
              frame->transform_count = queue->transform_counts[index];
              frame->frame_number = queue->frame_numbers[index];
              frame->generation = queue->generation;
              frame->was_taken = false;
              frame->from_history = true;
              result = 0;

              break;
            }
        }

      if (result != 0)
        {
          if (frame_number < oldest_frame_number)
            result = -1;
          else if (frame_number > newest_frame_number)
            result = 1;
          else
            // A sparse-cache miss inside its range needs a decoder request
            result = 1;
        }
    }

  platform_mutex_unlock (&queue->mutex);

  return result;
}

s32
frame_queue_history_find (FrameQueue *queue, s64 frame_number,
                          FrameQueueFrame *frame)
{
  return frame_queue_history_access (queue, frame_number, frame, false);
}

s32
frame_queue_history_select (FrameQueue *queue, s64 frame_number,
                            FrameQueueFrame *frame)
{
  return frame_queue_history_access (queue, frame_number, frame, true);
}

void
frame_queue_history_release (FrameQueue *queue, FrameQueueFrame frame)
{
  assert (queue != NULL && frame.from_history && frame.index >= 0
          && frame.index < queue->capacity);

  platform_mutex_lock (&queue->mutex);

  if (frame.generation != queue->generation)
    {
      assert (queue->history_readers[frame.index] > 0);
      --queue->history_readers[frame.index];
      if (queue->history_readers[frame.index] == 0)
        {
          queue->occupied[frame.index] = false;
          queue->history_pinned[frame.index] = false;
          platform_condition_signal (&queue->slot_available);
        }

      platform_mutex_unlock (&queue->mutex);
      return;
    }

  assert (queue->history_readers[frame.index] > 0);

  --queue->history_readers[frame.index];

  platform_condition_broadcast (&queue->slot_available);
  platform_mutex_unlock (&queue->mutex);
}

void
frame_queue_requeue_front (FrameQueue *queue, FrameQueueFrame frame)
{
  assert (queue != NULL && frame.was_taken && !frame.from_history
          && frame.index >= 0 && frame.index < queue->capacity);

  platform_mutex_lock (&queue->mutex);

  // Mismatch of generations: free slot
  if (frame.generation != queue->generation)
    {
      queue->occupied[frame.index] = false;
      platform_condition_signal (&queue->slot_available);
      platform_mutex_unlock (&queue->mutex);
      return;
    }

  assert (queue->occupied[frame.index]
          && queue->ready_count < queue->capacity);

  // Match: move head back
  queue->ready_head
      = (queue->ready_head + queue->capacity - 1) % queue->capacity;
  queue->ready_indices[queue->ready_head] = frame.index;
  ++queue->ready_count;

  platform_condition_signal (&queue->frame_ready);
  platform_mutex_unlock (&queue->mutex);
}

// Helper threading functions

void
frame_queue_finish (FrameQueue *queue, s32 result)
{
  assert (queue != NULL && (result == 1 || result < 0));

  platform_mutex_lock (&queue->mutex);

  queue->terminal_result = result;
  queue->producer_finished = true;

  platform_condition_broadcast (&queue->frame_ready);
  platform_condition_broadcast (&queue->slot_available);
  platform_mutex_unlock (&queue->mutex);
}

void
frame_queue_stop (FrameQueue *queue)
{
  assert (queue != NULL);

  platform_mutex_lock (&queue->mutex);

  queue->stopped = true;

  platform_condition_broadcast (&queue->frame_ready);
  platform_condition_broadcast (&queue->slot_available);
  platform_mutex_unlock (&queue->mutex);
}

bool
frame_queue_should_stop (FrameQueue *queue)
{
  assert (queue != NULL);

  bool stopped;

  platform_mutex_lock (&queue->mutex);
  stopped = queue->stopped;
  platform_mutex_unlock (&queue->mutex);

  return stopped;
}

s32
frame_queue_result (FrameQueue *queue)
{
  assert (queue != NULL);

  s32 result;
  platform_mutex_lock (&queue->mutex);
  result = queue->terminal_result;
  platform_mutex_unlock (&queue->mutex);

  return result;
}
