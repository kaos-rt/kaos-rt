/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Byte FIFO backed by caller-provided storage.
 */

#include "fsm_ring_buffer.h"

#include <string.h>

bool fsm_ring_init(fsm_ring_t *buffer, unsigned char *storage, size_t capacity)
{
    const bool valid = (buffer != NULL) && (storage != NULL) && (capacity != 0U);

    if (valid)
    {
        buffer->storage = storage;
        buffer->capacity = capacity;
        buffer->read_pos = 0U;
        buffer->used = 0U;
    }

    return valid;
}

void fsm_ring_clear(fsm_ring_t *buffer)
{
    buffer->read_pos = 0U;
    buffer->used = 0U;
}

size_t fsm_ring_used(const fsm_ring_t *buffer)
{
    return buffer->used;
}

size_t fsm_ring_avail(const fsm_ring_t *buffer)
{
    return buffer->capacity - buffer->used;
}

/* Advance from read_pos without overflowing the index sum. */
static inline size_t fsm_ring_position(const fsm_ring_t *buffer, size_t offset)
{
    const size_t wrap_at = buffer->capacity - offset;
    return (buffer->read_pos >= wrap_at) ? (buffer->read_pos - wrap_at) : (buffer->read_pos + offset);
}

bool fsm_ring_put_byte(fsm_ring_t *buffer, unsigned char byte)
{
    const size_t used = buffer->used;
    bool written = false;

    if (used < buffer->capacity)
    {
        buffer->storage[fsm_ring_position(buffer, used)] = byte;
        buffer->used = used + 1U;
        written = true;
    }

    return written;
}

static inline void fsm_ring_append(fsm_ring_t *buffer, const unsigned char *source, size_t length)
{
    if (length != 0U)
    {
        const size_t write_pos = fsm_ring_position(buffer, buffer->used);
        const size_t write_to_end = buffer->capacity - write_pos;
        const size_t first = (length < write_to_end) ? length : write_to_end;

        (void)memcpy(&buffer->storage[write_pos], source, first);
        if (length > first)
        {
            (void)memcpy(buffer->storage, &source[first], length - first);
        }

        buffer->used += length;
    }
}

size_t fsm_ring_write(fsm_ring_t *buffer, const unsigned char *source, size_t count)
{
    const size_t free_bytes = fsm_ring_avail(buffer);
    const size_t length = (count < free_bytes) ? count : free_bytes;
    fsm_ring_append(buffer, source, length);

    return length;
}

bool fsm_ring_try_write(fsm_ring_t *buffer, const unsigned char *source, size_t count)
{
    const bool fits = count <= fsm_ring_avail(buffer);
    if (fits)
    {
        fsm_ring_append(buffer, source, count);
    }

    return fits;
}

static inline void fsm_ring_copy_out(const fsm_ring_t *buffer, size_t position, size_t to_end, unsigned char *destination, size_t count)
{
    const size_t first = (count < to_end) ? count : to_end;

    (void)memcpy(destination, &buffer->storage[position], first);
    if (count > first)
    {
        (void)memcpy(&destination[first], buffer->storage, count - first);
    }
}

size_t fsm_ring_read(fsm_ring_t *buffer, unsigned char *destination, size_t count)
{
    const size_t length = (count < buffer->used) ? count : buffer->used;

    if (length != 0U)
    {
        const size_t position = buffer->read_pos;
        const size_t to_end = buffer->capacity - position;

        fsm_ring_copy_out(buffer, position, to_end, destination, length);

        buffer->read_pos = (length < to_end) ? (position + length) : (length - to_end);
        buffer->used -= length;
    }

    return length;
}

size_t fsm_ring_read_back(fsm_ring_t *buffer, unsigned char *destination, size_t count)
{
    const size_t length = (count < buffer->used) ? count : buffer->used;
    if (length != 0U)
    {
        const size_t remaining = buffer->used - length;
        const size_t position = fsm_ring_position(buffer, remaining);

        fsm_ring_copy_out(buffer, position, buffer->capacity - position, destination, length);

        buffer->used = remaining;
    }

    return length;
}
