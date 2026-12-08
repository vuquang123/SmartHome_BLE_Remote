# Cấu Hình Nhanh Trên App nRF Connect For Mobile (Android)

> Có thể dùng app [SmartHome BLE Remote](../README.md#2-build-app-android) để tự tăng `SEQ` và xem khung UART Fig.13 dự kiến trong **Debug** → **Mở gói HEX**. Hướng dẫn bên dưới dành cho việc kiểm tra thủ công từng gói bằng **nRF Connect for Mobile**.

Dùng ứng dụng **nRF Connect for Mobile** (miễn phí trên Google Play) để phát gói **BLE Advertising** (Connectionless) gửi lệnh sang **MCU1 (ESP32)** mà chưa cần biên dịch app Android riêng.

## 1. Các Bước Thiết Lập Advertiser
1. Mở **nRF Connect** $\rightarrow$ chọn tab **ADVERTISER** ở thanh dưới cùng.
2. Nhấn nút **`+`** (Create new advertiser packet).
3. Đặt tên cấu hình (ví dụ `SmartHome_R1_ON`).
4. Ở mục **Advertising Data**, nhấn **ADD RECORD** $\rightarrow$ chọn **Manufacturer Data**:
   - **Company ID:** `0xFFFF` *(Test / Internal Use)*
   - **Data (Hex):** nhập chuỗi hex theo cấu trúc bên dưới (lưu ý: **không** nhập lại `FF FF` vào ô Data vì app đã tự điền Company ID vào 2 byte đầu).
5. Bật công tắc **Advertise** $\rightarrow$ ESP32 sẽ bắt ngay lập tức, đóng Frame UART (`0xAB 0xCD ... 0xE1 0xE2 CRC`) truyền sang STM32F103RCT6.

## 2. Cấu Trúc Ô "Data (Hex)" Trong nRF Connect
```text
[53 48] [4E 68 6F 6D 35] [SEQ] [CMD] [PARAM_LEN] [PARAMS...]
  "SH"         "Nhom5"   1B    1B      1B        0..N bytes
```
> **Lưu ý:** Mỗi lần muốn gửi lại **cùng một lệnh** (hoặc gửi lệnh mới), hãy đổi giá trị `SEQ` (ví dụ `01` $\rightarrow$ `02` $\rightarrow$ `03`...) vì ESP32 lọc bỏ gói trùng `SEQ` để tránh bật/tắt lặp lại liên tục trong lúc điện thoại phát quảng bá.

## 3. Bảng Preset Copy Nhanh Để Demo
| Kịch bản demo | Company ID | Data (Hex) nhập vào nRF Connect | Giải thích |
| :--- | :--- | :--- | :--- |
| **Relay 1 ON** | `0xFFFF` | `53 48 4E 68 6F 6D 35 01 01 02 01 01` | `SEQ=01`, `CMD=01 (SET_RELAY)`, `LEN=02`, Relay 1 = ON |
| **Relay 1 OFF** | `0xFFFF` | `53 48 4E 68 6F 6D 35 02 01 02 01 00` | `SEQ=02`, `CMD=01 (SET_RELAY)`, `LEN=02`, Relay 1 = OFF |
| **Relay 2 ON** | `0xFFFF` | `53 48 4E 68 6F 6D 35 03 01 02 02 01` | `SEQ=03`, `CMD=01 (SET_RELAY)`, `LEN=02`, Relay 2 = ON |
| **Relay 2 OFF** | `0xFFFF` | `53 48 4E 68 6F 6D 35 04 01 02 02 00` | `SEQ=04`, `CMD=01 (SET_RELAY)`, `LEN=02`, Relay 2 = OFF |
| **PWM 0%** | `0xFFFF` | `53 48 4E 68 6F 6D 35 05 02 02 01 00` | `SEQ=05`, `CMD=02 (SET_PWM)`, `LEN=02`, CH1 = 0% |
| **PWM 50%** | `0xFFFF` | `53 48 4E 68 6F 6D 35 06 02 02 01 32` | `SEQ=06`, `CMD=02 (SET_PWM)`, `LEN=02`, CH1 = 50% (`0x32`) |
| **PWM 100%** | `0xFFFF` | `53 48 4E 68 6F 6D 35 07 02 02 01 64` | `SEQ=07`, `CMD=02 (SET_PWM)`, `LEN=02`, CH1 = 100% (`0x64`) |
| **Servo 0°** | `0xFFFF` | `53 48 4E 68 6F 6D 35 08 03 01 00` | `SEQ=08`, `CMD=03 (SET_SERVO)`, `LEN=01`, 0° |
| **Servo 90°** | `0xFFFF` | `53 48 4E 68 6F 6D 35 09 03 01 5A` | `SEQ=09`, `CMD=03 (SET_SERVO)`, `LEN=01`, 90° (`0x5A`) |
| **Servo 180°** | `0xFFFF` | `53 48 4E 68 6F 6D 35 0A 03 01 B4` | `SEQ=0A`, `CMD=03 (SET_SERVO)`, `LEN=01`, 180° (`0xB4`) |
| **Tắt tất cả** | `0xFFFF` | `53 48 4E 68 6F 6D 35 0B 04 00` | `SEQ=0B`, `CMD=04 (ALL_OFF)`, `LEN=00` |
| **Hỏi trạng thái** | `0xFFFF` | `53 48 4E 68 6F 6D 35 0C 05 00` | `SEQ=0C`, `CMD=05 (GET_STATUS)`, `LEN=00` |

Bạn cũng có thể sinh nhanh mọi chuỗi hex bằng lệnh:
```bash
python tools/frame_builder.py --ble --seq 1 --cmd 0x01 --params 01 01
```
