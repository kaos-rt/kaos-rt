/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Byte FIFO backed by caller-provided storage. All capacity bytes are usable.
 * Build kaos_ring_buffer.c with the application.
 * Serialize all operations on each instance. Treat its fields as internal.
 */

#ifndef KAOS_RING_BUFFER_H_
#define KAOS_RING_BUFFER_H_

#include <stdbool.h>
#include <stddef.h>

typedef struct
{
    unsigned char *storage;
    size_t capacity;
    size_t read_pos;
    size_t used;
} kaos_ring_t;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initialize an empty buffer over capacity bytes of writable storage.
 * Keep the storage valid, exclusive to the buffer and disjoint from its descriptor.
 * A null pointer or zero capacity returns false and leaves the buffer unchanged.
 */
bool kaos_ring_init(kaos_ring_t *buffer, unsigned char *storage, size_t capacity);

/* Discard all bytes from an initialized buffer without overwriting its storage. */
void kaos_ring_clear(kaos_ring_t *buffer);

/* Return the number of stored bytes in an initialized buffer. */
size_t kaos_ring_used(const kaos_ring_t *buffer);

/* Return the number of bytes that can still be written to an initialized buffer. */
size_t kaos_ring_avail(const kaos_ring_t *buffer);

/* Append one byte to an initialized buffer. On full, return false and preserve the contents. */
bool kaos_ring_put_byte(kaos_ring_t *buffer, unsigned char byte);

/*
 * Use an initialized buffer and a count-byte input or output range disjoint
 * from the buffer descriptor and backing storage. A zero count permits a null
 * data pointer.
 */

/* Append as many bytes as fit and return the number written. Preserve previously queued bytes. */
size_t kaos_ring_write(kaos_ring_t *buffer, const unsigned char *source, size_t count);

/* Append the entire block or return false and leave the buffer unchanged. A zero count succeeds. */
bool kaos_ring_try_write(kaos_ring_t *buffer, const unsigned char *source, size_t count);

/* Remove the oldest available bytes and return the number read. Leave any unread output bytes intact. */
size_t kaos_ring_read(kaos_ring_t *buffer, unsigned char *destination, size_t count);

/* Remove the newest available bytes in insertion order and return the number read. */
size_t kaos_ring_read_back(kaos_ring_t *buffer, unsigned char *destination, size_t count);

#ifdef __cplusplus
}
#endif

#endif /* KAOS_RING_BUFFER_H_ */
