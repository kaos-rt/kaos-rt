/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Queue of fixed-size records backed by a KAOS-RT ring buffer.
 * Serialize all operations on each instance. Treat its fields as internal.
 * MISRA C 11.5: the queue converts generic pointers to unsigned char pointers
 * to copy object representations within the byte ranges supplied by the caller.
 */

#ifndef KAOS_QUEUE_H_
#define KAOS_QUEUE_H_

#include <stdint.h>

#include "kaos_ring_buffer.h"

typedef struct
{
    kaos_ring_t buffer;
    size_t item_size;
} kaos_queue_t;

/*
 * Initialize an empty queue. Capacity is the number of records and storage
 * must provide at least capacity * item_size writable bytes disjoint from the
 * queue descriptor. Use trivially copyable record types in C++. A null pointer,
 * zero capacity, zero item size, or size overflow returns false and leaves the
 * queue unchanged.
 */
static inline bool kaos_queue_init(kaos_queue_t *queue, void *storage, size_t capacity, size_t item_size)
{
    bool initialized = false;
    if ((queue != NULL) && (item_size != 0U) && (capacity <= (SIZE_MAX / item_size)))
    {
        initialized = kaos_ring_init(&queue->buffer, (unsigned char *)storage, capacity * item_size);
        if (initialized)
        {
            queue->item_size = item_size;
        }
    }

    return initialized;
}

/* Discard all records from an initialized queue without overwriting its storage. */
static inline void kaos_queue_clear(kaos_queue_t *queue)
{
    kaos_ring_clear(&queue->buffer);
}

/* Return the number of stored records in an initialized queue. */
static inline size_t kaos_queue_used(const kaos_queue_t *queue)
{
    return kaos_ring_used(&queue->buffer) / queue->item_size;
}

/* Return the number of records that can still be pushed to an initialized queue. */
static inline size_t kaos_queue_avail(const kaos_queue_t *queue)
{
    return kaos_ring_avail(&queue->buffer) / queue->item_size;
}

/*
 * Copy one record at a time. Use an initialized queue and a record range of
 * item_size bytes disjoint from the queue descriptor and its backing storage.
 * Capacity and occupancy are multiples of item_size, so each transfer copies
 * either a whole record or zero bytes.
 */

/* Append one record. On full, return false and leave the queue unchanged. */
static inline bool kaos_queue_try_push(kaos_queue_t *queue, const void *item)
{
    return kaos_ring_try_write(&queue->buffer, (const unsigned char *)item, queue->item_size);
}

/* Remove the oldest record. On empty, return false and leave item unchanged. */
static inline bool kaos_queue_try_pop(kaos_queue_t *queue, void *item)
{
    return kaos_ring_read(&queue->buffer, (unsigned char *)item, queue->item_size) != 0U;
}

/* Remove the newest record. On empty, return false and leave item unchanged. */
static inline bool kaos_queue_try_pop_back(kaos_queue_t *queue, void *item)
{
    return kaos_ring_read_back(&queue->buffer, (unsigned char *)item, queue->item_size) != 0U;
}

#endif /* KAOS_QUEUE_H_ */
