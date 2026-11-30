// VitaWave - lock free single producer / single consumer byte ring buffer.
// Used for decoded PCM (decode thread -> audio thread) and for compressed
// network data (stream thread -> decode thread).
#ifndef VW_RINGBUF_H
#define VW_RINGBUF_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t *data;
    uint32_t cap;   // always a power of two
    uint32_t mask;
    uint32_t rd;    // consumer index (atomic)
    uint32_t wr;    // producer index (atomic)
    bool     overflowed;
} RingBuf;

bool     rb_init(RingBuf *rb, uint32_t capacity_bytes);
void     rb_free(RingBuf *rb);
void     rb_reset(RingBuf *rb);
uint32_t rb_write(RingBuf *rb, const void *src, uint32_t len);
uint32_t rb_read(RingBuf *rb, void *dst, uint32_t len);
uint32_t rb_peek(RingBuf *rb, void *dst, uint32_t len);   // read without consuming
uint32_t rb_skip(RingBuf *rb, uint32_t len);
uint32_t rb_available(const RingBuf *rb);
uint32_t rb_space(const RingBuf *rb);
bool     rb_overflowed(const RingBuf *rb);
void     rb_clear_overflow(RingBuf *rb);

#endif
