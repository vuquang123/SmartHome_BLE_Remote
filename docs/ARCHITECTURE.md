# Kiến trúc, đấu nối và giao thức

## 1. Kiến trúc hệ thống

```text
[Điện thoại Android]
   │  BLE Legacy Advertising (Company ID 0xFFFF, Magic "SH", Group "Nhom5")
   ▼
[MCU1: ESP32 (ESP-IDF v6.1)]
   │  - NimBLE kiểm tra Company ID, Magic và Group ID, rồi dùng SEQ để chống lặp
   │  - Đóng gói ADI Fig.13 UART Frame + Chờ ACK (tối đa 3 lần retry)
   │  - UART2 RX Event Task -> SRAM CircularBuffer_t (pHead/pTail)
   ▼  UART 115200 bps 8N1 (3.3V)
[MCU2: STM32F103RCT6 (STM32CubeIDE)]
   │  - USART2_IRQHandler (RXNEIE) -> g_uart2_rx_cb trên SRAM (0x2000xxxx)
   │  - Main Loop kiểm tra (pHead != pTail) -> FSM tách Frame + kiểm CRC-16
   │  - Trả Frame ACK / NACK ngược về ESP32
   ├── Relay 1 & Relay 2: PC0, PC1 (kèm LED0 PA8, LED1 PD2)
   ├── PWM Dimmer / Quạt (1 kHz): PB0 (TIM3_CH3)
   └── Servo SG90 (50 Hz): PB6 (TIM4_CH1)
```

## 2. Sơ đồ đấu nối

| Tín hiệu | ESP32 (MCU1) | STM32F103RCT6 (MCU2) | Ghi chú |
| :--- | :--- | :--- | :--- |
| **UART TX $\rightarrow$ RX** | `GPIO17` (`UART2_TX`) | `PA3` (`USART2_RX`) | Cùng mức 3.3V, nối thẳng |
| **UART RX $\leftarrow$ TX** | `GPIO16` (`UART2_RX`) | `PA2` (`USART2_TX`) | Kênh trả Frame `ACK` / `NACK` |
| **Mass chung** | `GND` | `GND` | **Bắt buộc** nối chung GND |
| **Debug PC** | `USB` (`UART0`) | `ST-Link SWD` / `PA9` (`USART1_TX`) | Log & xem SRAM `Live Expressions` |
| **Relay 1 / LED0** | — | `PC0` / `PA8` | `PC0` kích mức 1, `PA8` LED onboard |
| **Relay 2 / LED1** | — | `PC1` / `PD2` | `PC1` kích mức 1, `PD2` LED onboard |
| **PWM 1 kHz** | — | `PB0` (`TIM3_CH3`) | Độ sáng LED / tốc độ quạt 0–100% |
| **Servo SG90** | — | `PB6` (`TIM4_CH1`) | Cấp **5V riêng** cho Servo, chung GND |

## 3. Định dạng gói tin

### A. Chặng BLE Advertising (Manufacturer Data `0xFF`)
| Offset | Kích thước | Nội dung |
| :--- | :--- | :--- |
| `0..1` | 2 byte | `Company ID = 0xFFFF` (`FF FF`) |
| `2..3` | 2 byte | `Magic ID = "SH"` (`53 48`) |
| `4..8` | 5 byte | Group ID `Nhom5` (ASCII `4E 68 6F 6D 35`) |
| `9` | 1 byte | `SEQ` (app dùng `0x01..0xFF`) |
| `10` | 1 byte | `CMD` (`0x01..0x05`) |
| `11` | 1 byte | `PARAM_LEN` |
| `12..` | `PARAM_LEN` byte | Tham số lệnh |

ESP32 chỉ nhận Group ID `Nhom5` và chuyển `SEQ`, `CMD` cùng tham số sang khung UART.

### B. Chặng UART theo Figure 13
```text
+--------+--------+-----+----+--------------+---------+---------+-------+-------+
| H1     | H2     | CMD | DL | DATA[0..DL-1]| T1      | T2      | CRC_H | CRC_L |
| 0xAB   | 0xCD   | 1B  | 1B | 0..32 bytes  | 0xE1    | 0xE2    | 1B    | 1B    |
+--------+--------+-----+----+--------------+---------+---------+-------+-------+
```
- **CRC-16/CCITT-FALSE** (`poly = 0x1021`, `init = 0xFFFF`) tính trên toàn bộ `6 + DL` byte từ `H1` đến `T2`.
- **Bảng lệnh (`CMD`):**
  - `0x01` `SET_RELAY`: `DATA = [SEQ, relay_id (1..2), state (0/1)]`
  - `0x02` `SET_PWM`: `DATA = [SEQ, ch (1), duty (0..100)]`
  - `0x03` `SET_SERVO`: `DATA = [SEQ, angle (0..180)]`
  - `0x04` `ALL_OFF`: `DATA = [SEQ]`
  - `0x05` `GET_STATUS`: `DATA = [SEQ]`
  - `0x80` `ACK` (STM32 $\rightarrow$ ESP32): `DATA = [acked_seq, 0x00, relay_mask, pwm_duty, servo_angle]`
  - `0x81` `NACK` (STM32 $\rightarrow$ ESP32): `DATA = [nacked_seq, err_code]` (`0x01` CRC, `0x02` LEN, `0x03` Trailer, `0x04` CMD, `0x05` Param)

Khung UART của dự án dựa trên bố cục Figure 13. Các giá trị header, trailer và CRC-16 được quy định trong dự án. [Analog Devices — UART: A Hardware Communication Protocol, Figure 13](https://www.analog.com/en/resources/analog-dialogue/articles/2020/11/24/18/10/uart-a-hardware-communication-protocol.html)
