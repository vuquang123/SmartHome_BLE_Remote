#ifndef UART_FRAME_PROTOCOL_H
#define UART_FRAME_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * UART Frame Protocol matching Figure 13 of:
 * "UART: A Hardware Communication Protocol" (Analog Dialogue Vol 54, No 4)
 *
 * Wire layout:
 * +--------+--------+-----+----+--------------+---------+---------+-------+-------+
 * | H1     | H2     | CMD | DL | DATA[0..DL-1]| T1      | T2      | CRC_H | CRC_L |
 * | 0xAB   | 0xCD   | 1B  | 1B | 0..32 bytes  | 0xE1    | 0xE2    | 1B    | 1B    |
 * +--------+--------+-----+----+--------------+---------+---------+-------+-------+
 *
 * CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) covers:
 * [H1, H2, CMD, DL, DATA[0..DL-1], T1, T2] (length = 6 + DL bytes).
 */
#define FRAME_HEADER_1       0xABU
#define FRAME_HEADER_2       0xCDU
#define FRAME_TRAILER_1      0xE1U
#define FRAME_TRAILER_2      0xE2U

#define FRAME_MAX_DATA_LEN   32U
#define FRAME_OVERHEAD_LEN   8U   /* H1 + H2 + CMD + DL + T1 + T2 + CRC_H + CRC_L */
#define FRAME_MAX_WIRE_LEN   (FRAME_OVERHEAD_LEN + FRAME_MAX_DATA_LEN)
#define FRAME_TIMEOUT_MS     50U

/* BLE Advertising Magic ID ("SH" = Smart Home) */
#define BLE_ADV_COMPANY_ID_LO 0xFFU
#define BLE_ADV_COMPANY_ID_HI 0xFFU
#define BLE_ADV_MAGIC_0       0x53U /* 'S' */
#define BLE_ADV_MAGIC_1       0x48U /* 'H' */

typedef enum {
    CMD_SET_RELAY  = 0x01U, /* DATA: [seq, relay_id (1..2), state (0..1)] */
    CMD_SET_PWM    = 0x02U, /* DATA: [seq, channel (1), duty (0..100)] */
    CMD_SET_SERVO  = 0x03U, /* DATA: [seq, angle (0..180)] */
    CMD_ALL_OFF    = 0x04U, /* DATA: [seq] (or empty) */
    CMD_GET_STATUS = 0x05U, /* DATA: [seq] (or empty) */
    CMD_ACK        = 0x80U, /* DATA: [acked_seq, status_code, relay_mask, pwm_duty, servo_angle] */
    CMD_NACK       = 0x81U  /* DATA: [nacked_seq, err_code] */
} FrameCmd_t;

typedef enum {
    FRAME_ERR_NONE        = 0x00U,
    FRAME_ERR_CRC         = 0x01U,
    FRAME_ERR_LEN         = 0x02U,
    FRAME_ERR_TRAILER     = 0x03U,
    FRAME_ERR_UNKNOWN_CMD = 0x04U,
    FRAME_ERR_BAD_PARAM   = 0x05U,
    FRAME_ERR_TIMEOUT     = 0x06U
} FrameErrCode_t;

typedef enum {
    FP_STATE_WAIT_H1 = 0,
    FP_STATE_WAIT_H2,
    FP_STATE_CMD,
    FP_STATE_DL,
    FP_STATE_DATA,
    FP_STATE_WAIT_T1,
    FP_STATE_WAIT_T2,
    FP_STATE_CRC_H,
    FP_STATE_CRC_L
} FrameParserState_t;

typedef enum {
    FP_PARSE_NONE = 0,
    FP_PARSE_OK,
    FP_PARSE_ERR_LEN,
    FP_PARSE_ERR_TRAILER,
    FP_PARSE_ERR_CRC,
    FP_PARSE_ERR_TIMEOUT
} FrameParseResult_t;

typedef struct {
    uint8_t cmd;
    uint8_t dl;
    uint8_t data[FRAME_MAX_DATA_LEN];
    uint16_t crc_received;
    uint16_t crc_calculated;
} UartFrame_t;

typedef struct {
    FrameParserState_t state;
    uint8_t cmd;
    uint8_t dl;
    uint8_t data_idx;
    uint8_t crc_h;
    uint8_t raw_buf[6U + FRAME_MAX_DATA_LEN]; /* [H1, H2, CMD, DL, DATA..., T1, T2] */
    uint32_t last_byte_ms;
    uint32_t ok_frames;
    uint32_t crc_errors;
    uint32_t len_errors;
    uint32_t trailer_errors;
    uint32_t timeout_errors;
} FrameParser_t;

/**
 * @brief Compute CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF).
 */
uint16_t frame_crc16_ccitt(const uint8_t *buf, size_t len);

/**
 * @brief Build a complete ADI Figure 13 UART frame.
 * @return Total wire length (8 + dl) on success, or 0 on invalid arguments.
 */
size_t frame_build(uint8_t cmd, const uint8_t *data, uint8_t dl,
                   uint8_t *out_buf, size_t out_cap);

/**
 * @brief Initialize/reset the FSM frame parser.
 */
void frame_parser_init(FrameParser_t *p);

/**
 * @brief Feed one received byte into the frame parser FSM.
 */
FrameParseResult_t frame_parser_feed_byte(FrameParser_t *p, uint8_t byte,
                                          uint32_t now_ms, UartFrame_t *out_frame);

/**
 * @brief Check for inter-byte timeout (>= FRAME_TIMEOUT_MS) while mid-frame.
 */
FrameParseResult_t frame_parser_check_timeout(FrameParser_t *p, uint32_t now_ms);

/**
 * @brief Human-readable command name for logging.
 */
const char *frame_cmd_name(uint8_t cmd);

/**
 * @brief Human-readable error name for logging.
 */
const char *frame_err_name(uint8_t err_code);

#ifdef __cplusplus
}
#endif

#endif /* UART_FRAME_PROTOCOL_H */
