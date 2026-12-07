/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Byte FIFO backed by caller-provided storage.
 */

#include "kaos_ring_buffer.h"

#include <string.h>

bool kaos_ring_init(kaos_ring_t *buffer, unsigned char *storage, size_t capacity)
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

void kaos_ring_clear(kaos_ring_t *buffer)
{
    buffer->read_pos = 0U;
    buffer->used = 0U;
}

size_t kaos_ring_used(const kaos_ring_t *buffer)
{
    return buffer->used;
}

size_t kaos_ring_avail(const kaos_ring_t *buffer)
{
    return buffer->capacity - buffer->used;
}

/* Advance from read_pos without overflowing the index sum. */
static inline size_t kaos_ring_position(const kaos_ring_t *buffer, size_t offset)
{
    const size_t wrap_at = buffer->capacity - offset;
    return (buffer->read_pos >= wrap_at) ? (buffer->read_pos - wrap_at) : (buffer->read_pos + offset);
}

bool kaos_ring_put_byte(kaos_ring_t *buffer, unsigned char byte)
{
    const size_t used = buffer->used;
    bool written = false;

    if (used < buffer->capacity)
    {
        buffer->storage[kaos_ring_position(buffer, used)] = byte;
        buffer->used = used + 1U;
        written = true;
    }

    return written;
}

static inline void kaos_ring_append(kaos_ring_t *buffer, const unsigned char *source, size_t length)
{
    if (length != 0U)
    {
        const size_t write_pos = kaos_ring_position(buffer, buffer->used);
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

size_t kaos_ring_write(kaos_ring_t *buffer, const unsigned char *source, size_t count)
{
    const size_t free_bytes = kaos_ring_avail(buffer);
    const size_t length = (count < free_bytes) ? count : free_bytes;
    kaos_ring_append(buffer, source, length);

    return length;
}

bool kaos_ring_try_write(kaos_ring_t *buffer, const unsigned char *source, size_t count)
{
    const bool fits = count <= kaos_ring_avail(buffer);
    if (fits)
    {
        kaos_ring_append(buffer, source, count);
    }

    return fits;
}

static inline void kaos_ring_copy_out(const kaos_ring_t *buffer, size_t position, size_t to_end, unsigned char *destination, size_t count)
{
    const size_t first = (count < to_end) ? count : to_end;

    (void)memcpy(destination, &buffer->storage[position], first);
    if (count > first)
    {
        (void)memcpy(&destination[first], buffer->storage, count - first);
    }
}

size_t kaos_ring_read(kaos_ring_t *buffer, unsigned char *destination, size_t count)
{
    const size_t length = (count < buffer->used) ? count : buffer->used;

    if (length != 0U)
    {
        const size_t position = buffer->read_pos;
        const size_t to_end = buffer->capacity - position;

        kaos_ring_copy_out(buffer, position, to_end, destination, length);

        buffer->read_pos = (length < to_end) ? (position + length) : (length - to_end);
        buffer->used -= length;
    }

    return length;
}

size_t kaos_ring_read_back(kaos_ring_t *buffer, unsigned char *destination, size_t count)
{
    const size_t length = (count < buffer->used) ? count : buffer->used;
    if (length != 0U)
    {
        const size_t remaining = buffer->used - length;
        const size_t position = kaos_ring_position(buffer, remaining);

        kaos_ring_copy_out(buffer, position, buffer->capacity - position, destination, length);

        buffer->used = remaining;
    }

    return length;
}
