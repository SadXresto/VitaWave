#include "core/ringbuf.h"

#include <stdlib.h>
#include <string.h>

bool rb_init(RingBuf *rb, uint32_t capacity_bytes) {
    uint32_t cap = 1;
    while (cap < capacity_bytes) {
        if (cap > (1u << 30)) return false;
        cap <<= 1;
    }
    rb->data = (uint8_t *)malloc(cap);
    if (!rb->data) return false;
    rb->cap = cap;
    rb->mask = cap - 1;
    rb->rd = 0;
    rb->wr = 0;
    rb->overflowed = false;
    return true;
}

void rb_free(RingBuf *rb) {
    free(rb->data);
    rb->data = NULL;
    rb->cap = rb->mask = 0;
    rb->rd = rb->wr = 0;
}

void rb_reset(RingBuf *rb) {
    __atomic_store_n(&rb->rd, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&rb->wr, 0, __ATOMIC_RELEASE);
    rb->overflowed = false;
}

uint32_t rb_space(const RingBuf *rb) {
    uint32_t wr = __atomic_load_n(&rb->wr, __ATOMIC_ACQUIRE);
    uint32_t rd = __atomic_load_n(&rb->rd, __ATOMIC_ACQUIRE);
    return rb->cap - (wr - rd) - 1;
}

uint32_t rb_available(const RingBuf *rb) {
    uint32_t wr = __atomic_load_n(&rb->wr, __ATOMIC_ACQUIRE);
    uint32_t rd = __atomic_load_n(&rb->rd, __ATOMIC_ACQUIRE);
    return wr - rd;
}

uint32_t rb_write(RingBuf *rb, const void *src, uint32_t len) {
    if (!rb->data || !len) return 0;
    uint32_t space = rb_space(rb);
    if (len > space) {
        rb->overflowed = true;
        len = space;
    }
    uint32_t wr = rb->wr;
    uint32_t pos = wr & rb->mask;
    uint32_t first = rb->cap - pos;
    if (first > len) first = len;
    memcpy(rb->data + pos, src, first);
    if (len > first) memcpy(rb->data, (const uint8_t *)src + first, len - first);
    __atomic_store_n(&rb->wr, wr + len, __ATOMIC_RELEASE);
    return len;
}

uint32_t rb_read(RingBuf *rb, void *dst, uint32_t len) {
    if (!rb->data || !len) return 0;
    uint32_t avail = rb_available(rb);
    if (len > avail) len = avail;
    if (!len) return 0;
    uint32_t rd = rb->rd;
    uint32_t pos = rd & rb->mask;
    uint32_t first = rb->cap - pos;
    if (first > len) first = len;
    memcpy(dst, rb->data + pos, first);
    if (len > first) memcpy((uint8_t *)dst + first, rb->data, len - first);
    __atomic_store_n(&rb->rd, rd + len, __ATOMIC_RELEASE);
    return len;
}

uint32_t rb_peek(RingBuf *rb, void *dst, uint32_t len) {
    if (!rb->data || !len) return 0;
    uint32_t avail = rb_available(rb);
    if (len > avail) len = avail;
    if (!len) return 0;
    uint32_t rd = rb->rd;
    uint32_t pos = rd & rb->mask;
    uint32_t first = rb->cap - pos;
    if (first > len) first = len;
    memcpy(dst, rb->data + pos, first);
    if (len > first) memcpy((uint8_t *)dst + first, rb->data, len - first);
    return len;
}

uint32_t rb_skip(RingBuf *rb, uint32_t len) {
    uint32_t avail = rb_available(rb);
    if (len > avail) len = avail;
    if (len) __atomic_store_n(&rb->rd, rb->rd + len, __ATOMIC_RELEASE);
    return len;
}

bool rb_overflowed(const RingBuf *rb) { return rb->overflowed; }
void rb_clear_overflow(RingBuf *rb) { rb->overflowed = false; }
