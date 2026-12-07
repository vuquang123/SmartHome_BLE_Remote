#ifndef CIRCULAR_BUFFER_H
#define CIRCULAR_BUFFER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Circular buffer capacity in bytes.
 * Usable data capacity is (CB_BUFFER_SIZE - 1) because one slot
 * distinguishes empty (pHead == pTail) from full (next(pHead) == pTail).
 */
#define CB_BUFFER_SIZE 256U

/**
 * Pointer-based Circular Buffer allocated in MCU internal SRAM
 * (e.g., 0x2000xxxx on STM32F103RCT6).
 *
 * Producer (UART RX ISR) advances pHead.
 * Consumer (Main loop / parser task) advances pTail.
 * Unread data exists whenever (pHead != pTail).
 */
typedef struct {
    uint8_t buffer[CB_BUFFER_SIZE];   /* Allocated in SRAM */
    uint8_t * volatile pHead;         /* Write pointer (updated in RX ISR) */
    uint8_t * volatile pTail;         /* Read pointer  (updated in Main loop / Task) */
    uint8_t *pEnd;                    /* &buffer[CB_BUFFER_SIZE] */
    volatile uint32_t overflow_count; /* Incremented when buffer is full */
    volatile uint32_t total_rx_bytes; /* Total bytes pushed */
} CircularBuffer_t;

/**
 * @brief Initialize circular buffer pointers and counters.
 */
void cb_init(CircularBuffer_t *cb);

/**
 * @brief Check if unread data exists in the buffer (pHead != pTail).
 */
bool cb_has_data(const CircularBuffer_t *cb);

/**
 * @brief Check if the circular buffer is full.
 */
bool cb_is_full(const CircularBuffer_t *cb);

/**
 * @brief Push one byte from UART RX interrupt context.
 * @return true on success, false if buffer is full (overflow_count incremented).
 */
bool cb_push_isr(CircularBuffer_t *cb, uint8_t byte);

/**
 * @brief Pop one byte from main loop / consumer task context.
 * @return true on success, false if buffer is empty (pHead == pTail).
 */
bool cb_pop(CircularBuffer_t *cb, uint8_t *out_byte);

/**
 * @brief Return number of unread bytes currently stored in SRAM buffer.
 */
uint16_t cb_available(const CircularBuffer_t *cb);

/**
 * @brief Return pHead byte offset relative to buffer[0] (0..CB_BUFFER_SIZE-1).
 */
uint16_t cb_head_offset(const CircularBuffer_t *cb);

/**
 * @brief Return pTail byte offset relative to buffer[0] (0..CB_BUFFER_SIZE-1).
 */
uint16_t cb_tail_offset(const CircularBuffer_t *cb);

#ifdef __cplusplus
}
#endif

#endif /* CIRCULAR_BUFFER_H */
