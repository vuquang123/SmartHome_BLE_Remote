#include "circular_buffer.h"
#include <stddef.h>
#include <string.h>

static uint8_t *cb_next_ptr(const CircularBuffer_t *cb, uint8_t *ptr)
{
    uint8_t *next = ptr + 1;
    if (next >= cb->pEnd) {
        next = (uint8_t *)cb->buffer;
    }
    return next;
}

void cb_init(CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return;
    }
    memset(cb->buffer, 0, sizeof(cb->buffer));
    cb->pHead = cb->buffer;
    cb->pTail = cb->buffer;
    cb->pEnd = &cb->buffer[CB_BUFFER_SIZE];
    cb->overflow_count = 0U;
    cb->total_rx_bytes = 0U;
}

bool cb_has_data(const CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return false;
    }
    return (cb->pHead != cb->pTail);
}

bool cb_is_full(const CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return true;
    }
    uint8_t *next = cb_next_ptr(cb, cb->pHead);
    return (next == cb->pTail);
}

bool cb_push_isr(CircularBuffer_t *cb, uint8_t byte)
{
    if (cb == NULL) {
        return false;
    }

    uint8_t *head = cb->pHead;
    uint8_t *next = cb_next_ptr(cb, head);

    if (next == cb->pTail) {
        cb->overflow_count++;
        return false;
    }

    *head = byte;
    cb->pHead = next;
    cb->total_rx_bytes++;
    return true;
}

bool cb_pop(CircularBuffer_t *cb, uint8_t *out_byte)
{
    if (cb == NULL || out_byte == NULL) {
        return false;
    }

    uint8_t *tail = cb->pTail;
    if (cb->pHead == tail) {
        return false;
    }

    *out_byte = *tail;
    cb->pTail = cb_next_ptr(cb, tail);
    return true;
}

uint16_t cb_available(const CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return 0U;
    }

    uint8_t *head = cb->pHead;
    uint8_t *tail = cb->pTail;

    if (head >= tail) {
        return (uint16_t)(head - tail);
    }
    return (uint16_t)(CB_BUFFER_SIZE - (uint16_t)(tail - head));
}

uint16_t cb_head_offset(const CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return 0U;
    }
    return (uint16_t)(cb->pHead - cb->buffer);
}

uint16_t cb_tail_offset(const CircularBuffer_t *cb)
{
    if (cb == NULL) {
        return 0U;
    }
    return (uint16_t)(cb->pTail - cb->buffer);
}
