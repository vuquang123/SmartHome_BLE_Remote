#include "uart_frame_protocol.h"
#include <string.h>

uint16_t frame_crc16_ccitt(const uint8_t *buf, size_t len)
{
    uint16_t crc = 0xFFFFU;
    if (buf == NULL) {
        return crc;
    }

    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)buf[i] << 8);
        for (uint8_t bit = 0; bit < 8U; bit++) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

size_t frame_build(uint8_t cmd, const uint8_t *data, uint8_t dl,
                   uint8_t *out_buf, size_t out_cap)
{
    if (out_buf == NULL || dl > FRAME_MAX_DATA_LEN) {
        return 0U;
    }
    if (dl > 0U && data == NULL) {
        return 0U;
    }

    size_t wire_len = (size_t)FRAME_OVERHEAD_LEN + (size_t)dl;
    if (out_cap < wire_len) {
        return 0U;
    }

    size_t idx = 0U;
    out_buf[idx++] = FRAME_HEADER_1;
    out_buf[idx++] = FRAME_HEADER_2;
    out_buf[idx++] = cmd;
    out_buf[idx++] = dl;

    if (dl > 0U) {
        memcpy(&out_buf[idx], data, dl);
        idx += dl;
    }

    out_buf[idx++] = FRAME_TRAILER_1;
    out_buf[idx++] = FRAME_TRAILER_2;

    uint16_t crc = frame_crc16_ccitt(out_buf, idx);
    out_buf[idx++] = (uint8_t)((crc >> 8) & 0xFFU);
    out_buf[idx++] = (uint8_t)(crc & 0xFFU);

    return idx;
}

void frame_parser_init(FrameParser_t *p)
{
    if (p == NULL) {
        return;
    }
    memset(p, 0, sizeof(*p));
    p->state = FP_STATE_WAIT_H1;
}

static void populate_partial_frame(const FrameParser_t *p, UartFrame_t *out_frame)
{
    if (out_frame == NULL) {
        return;
    }
    memset(out_frame, 0, sizeof(*out_frame));
    out_frame->cmd = p->cmd;
    out_frame->dl = p->dl;
    if (p->dl > 0U && p->dl <= FRAME_MAX_DATA_LEN) {
        memcpy(out_frame->data, &p->raw_buf[4], p->dl);
    }
}

FrameParseResult_t frame_parser_feed_byte(FrameParser_t *p, uint8_t byte,
                                          uint32_t now_ms, UartFrame_t *out_frame)
{
    if (p == NULL) {
        return FP_PARSE_NONE;
    }

    p->last_byte_ms = now_ms;

    switch (p->state) {
    case FP_STATE_WAIT_H1:
        if (byte == FRAME_HEADER_1) {
            p->raw_buf[0] = FRAME_HEADER_1;
            p->state = FP_STATE_WAIT_H2;
        }
        return FP_PARSE_NONE;

    case FP_STATE_WAIT_H2:
        if (byte == FRAME_HEADER_2) {
            p->raw_buf[1] = FRAME_HEADER_2;
            p->state = FP_STATE_CMD;
        } else if (byte == FRAME_HEADER_1) {
            /* Stay in WAIT_H2 so sequences like 0xAB 0xAB 0xCD sync properly */
            p->raw_buf[0] = FRAME_HEADER_1;
            p->state = FP_STATE_WAIT_H2;
        } else {
            p->state = FP_STATE_WAIT_H1;
        }
        return FP_PARSE_NONE;

    case FP_STATE_CMD:
        p->cmd = byte;
        p->raw_buf[2] = byte;
        p->state = FP_STATE_DL;
        return FP_PARSE_NONE;

    case FP_STATE_DL:
        p->dl = byte;
        p->raw_buf[3] = byte;
        p->data_idx = 0U;
        if (p->dl > FRAME_MAX_DATA_LEN) {
            p->len_errors++;
            if (out_frame != NULL) {
                memset(out_frame, 0, sizeof(*out_frame));
                out_frame->cmd = p->cmd;
                out_frame->dl = p->dl;
            }
            p->state = FP_STATE_WAIT_H1;
            return FP_PARSE_ERR_LEN;
        }
        p->state = (p->dl == 0U) ? FP_STATE_WAIT_T1 : FP_STATE_DATA;
        return FP_PARSE_NONE;

    case FP_STATE_DATA:
        p->raw_buf[4U + p->data_idx] = byte;
        p->data_idx++;
        if (p->data_idx >= p->dl) {
            p->state = FP_STATE_WAIT_T1;
        }
        return FP_PARSE_NONE;

    case FP_STATE_WAIT_T1:
        if (byte != FRAME_TRAILER_1) {
            p->trailer_errors++;
            populate_partial_frame(p, out_frame);
            p->state = (byte == FRAME_HEADER_1) ? FP_STATE_WAIT_H2 : FP_STATE_WAIT_H1;
            if (p->state == FP_STATE_WAIT_H2) {
                p->raw_buf[0] = FRAME_HEADER_1;
            }
            return FP_PARSE_ERR_TRAILER;
        }
        p->raw_buf[4U + p->dl] = FRAME_TRAILER_1;
        p->state = FP_STATE_WAIT_T2;
        return FP_PARSE_NONE;

    case FP_STATE_WAIT_T2:
        if (byte != FRAME_TRAILER_2) {
            p->trailer_errors++;
            populate_partial_frame(p, out_frame);
            p->state = (byte == FRAME_HEADER_1) ? FP_STATE_WAIT_H2 : FP_STATE_WAIT_H1;
            if (p->state == FP_STATE_WAIT_H2) {
                p->raw_buf[0] = FRAME_HEADER_1;
            }
            return FP_PARSE_ERR_TRAILER;
        }
        p->raw_buf[5U + p->dl] = FRAME_TRAILER_2;
        p->state = FP_STATE_CRC_H;
        return FP_PARSE_NONE;

    case FP_STATE_CRC_H:
        p->crc_h = byte;
        p->state = FP_STATE_CRC_L;
        return FP_PARSE_NONE;

    case FP_STATE_CRC_L: {
        uint16_t rx_crc = (uint16_t)(((uint16_t)p->crc_h << 8) | (uint16_t)byte);
        uint16_t calc_crc = frame_crc16_ccitt(p->raw_buf, (size_t)6U + (size_t)p->dl);

        populate_partial_frame(p, out_frame);
        if (out_frame != NULL) {
            out_frame->crc_received = rx_crc;
            out_frame->crc_calculated = calc_crc;
        }

        p->state = FP_STATE_WAIT_H1;
        if (rx_crc != calc_crc) {
            p->crc_errors++;
            return FP_PARSE_ERR_CRC;
        }

        p->ok_frames++;
        return FP_PARSE_OK;
    }

    default:
        p->state = FP_STATE_WAIT_H1;
        return FP_PARSE_NONE;
    }
}

FrameParseResult_t frame_parser_check_timeout(FrameParser_t *p, uint32_t now_ms)
{
    if (p == NULL) {
        return FP_PARSE_NONE;
    }
    if (p->state != FP_STATE_WAIT_H1 &&
        (uint32_t)(now_ms - p->last_byte_ms) >= FRAME_TIMEOUT_MS) {
        p->state = FP_STATE_WAIT_H1;
        p->timeout_errors++;
        return FP_PARSE_ERR_TIMEOUT;
    }
    return FP_PARSE_NONE;
}

const char *frame_cmd_name(uint8_t cmd)
{
    switch (cmd) {
    case CMD_SET_RELAY:  return "SET_RELAY";
    case CMD_SET_PWM:    return "SET_PWM";
    case CMD_SET_SERVO:  return "SET_SERVO";
    case CMD_ALL_OFF:    return "ALL_OFF";
    case CMD_GET_STATUS: return "GET_STATUS";
    case CMD_ACK:        return "ACK";
    case CMD_NACK:       return "NACK";
    default:             return "UNKNOWN";
    }
}

const char *frame_err_name(uint8_t err_code)
{
    switch (err_code) {
    case FRAME_ERR_NONE:        return "NONE";
    case FRAME_ERR_CRC:         return "BAD_CRC";
    case FRAME_ERR_LEN:         return "BAD_LEN";
    case FRAME_ERR_TRAILER:     return "BAD_TRAILER";
    case FRAME_ERR_UNKNOWN_CMD: return "UNKNOWN_CMD";
    case FRAME_ERR_BAD_PARAM:   return "BAD_PARAM";
    case FRAME_ERR_TIMEOUT:     return "TIMEOUT";
    default:                    return "ERR_OTHER";
    }
}
