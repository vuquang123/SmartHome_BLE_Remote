# Hướng Dẫn Tích Hợp Vào STM32CubeIDE (STM32F103RCT6 - ARM Cortex-M3)

Chuẩn bị STM32CubeIDE, gói STM32CubeF1 và đầu nạp ST-Link. Tạo project CubeIDE ở một thư mục làm việc riêng để IDE sinh startup, linker script và thư viện HAL/CMSIS.

## 1. Tạo Project Mới Trong STM32CubeIDE
1. Mở **STM32CubeIDE** $\rightarrow$ **File $\rightarrow$ New $\rightarrow$ STM32 Project**.
2. Ở tab **MCU/MPU Selector**, gõ `STM32F103RCT6` (LQFP64, 256 KB Flash, **48 KB SRAM `0x20000000–0x2000BFFF`**) $\rightarrow$ **Next** $\rightarrow$ đặt tên project (ví dụ `MCU2_SmartDevice`) $\rightarrow$ **Finish**.
3. Trong file `.ioc` (Device Configuration Tool):
   - **System Core $\rightarrow$ SYS**: chọn `Debug = Serial Wire` (SWD cho ST-Link).
   - **System Core → RCC**. Chọn `HSE = Crystal/Ceramic Resonator` cho board có thạch anh 8 MHz. Trong **Clock Configuration**, chọn HSE làm nguồn PLL, PLL nhân 9 và dùng PLL làm SYSCLK. Đặt `HCLK = 72 MHz`, `APB1 = 36 MHz`, `APB2 = 72 MHz`.
   - **LƯU Ý QUAN TRỌNG**: **KHÔNG** bật `USART2`, `USART1`, `TIM3`, `TIM4` trong CubeMX `.ioc`! Lý do: code của chúng ta cấu hình thanh ghi trực tiếp (`uart_hw_stm32.c`, `smart_device_stm32.c`) và tự định nghĩa `USART2_IRQHandler()`. Nếu bật `USART2` trong `.ioc`, CubeMX sẽ sinh hàm `USART2_IRQHandler()` trong `stm32f1xx_it.c` gây lỗi trùng định nghĩa khi link.
4. Nhấn **Ctrl+S** để CubeIDE sinh mã nguồn `Core/Inc/main.h` và `Core/Src/main.c`.

## 2. Chép Source Code Vào Project CubeIDE
Copy toàn bộ các file trong thư mục `mcu2_stm32f103rct6/Core/` của đồ án vào thư mục `Core/` của project CubeIDE vừa tạo:
- `Core/Inc/`:
  - `board_pins.h`
  - `circular_buffer.h`
  - `uart_frame_protocol.h`
  - `uart_hw_stm32.h`
  - `smart_device_stm32.h`
  - `app_mcu2.h`
- `Core/Src/`:
  - `circular_buffer.c`
  - `uart_frame_protocol.c`
  - `uart_hw_stm32.c`
  - `smart_device_stm32.c`
  - `app_mcu2.c`

Trên Windows, có thể chép từ thư mục gốc của checkout bằng PowerShell. Đổi `$cubeProject` thành đường dẫn project vừa tạo.

```powershell
$cubeProject = 'C:\dev\MCU2_SmartDevice'
Copy-Item .\mcu2_stm32f103rct6\Core\Inc\*.h -Destination (Join-Path $cubeProject 'Core\Inc')
Copy-Item .\mcu2_stm32f103rct6\Core\Src\*.c -Destination (Join-Path $cubeProject 'Core\Src')
```

## 3. Chỉnh `Core/Src/main.c`
Trong `main.c` do CubeIDE sinh ra, chỉ cần thêm 3 dòng vào các vùng `USER CODE`:

```c
/* USER CODE BEGIN Includes */
#include "app_mcu2.h"
/* USER CODE END Includes */
```

```c
  /* USER CODE BEGIN 2 */
  App_MCU2_Init();
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN 3 */
    App_MCU2_Loop();
    /* USER CODE END 3 */
  }
```

Nhấn **Build (Ctrl+B)** $\rightarrow$ **0 errors, 0 warnings** $\rightarrow$ **Debug (F11)** qua ST-Link V2.

## 4. Đấu Nối Phần Cứng STM32F103RCT6 $\leftrightarrow$ ESP32 & Thiết Bị
| STM32F103RCT6 | Kết nối với | Ghi chú |
| :--- | :--- | :--- |
| `PA2` (`USART2_TX`) | ESP32 `GPIO16` (`RX2`) | Mức logic 3.3V, nối trực tiếp |
| `PA3` (`USART2_RX`) | ESP32 `GPIO17` (`TX2`) | Mức logic 3.3V, nối trực tiếp |
| `GND` | ESP32 `GND` + `GND` nguồn Servo | **Bắt buộc nối chung GND** |
| `PA9` (`USART1_TX`) | USB-UART RX (tuỳ chọn) | Xem log debug 115200 bps trên PC |
| `PC0` / `PA8` | Relay 1 / LED0 onboard | `PA8` sáng mức 0, `PC0` kích mức 1 |
| `PC1` / `PD2` | Relay 2 / LED1 onboard | `PD2` sáng mức 0, `PC1` kích mức 1 |
| `PB0` (`TIM3_CH3`) | LED dimmer / MOSFET quạt | PWM 1 kHz (0–100%) |
| `PB6` (`TIM4_CH1`) | Dây tín hiệu Servo SG90 | 50 Hz; cấp **5V riêng** cho Servo |

## 5. Cách Chứng Minh SRAM Circular Buffer Khi Vấn Đáp (Live Expressions)
1. Vào chế độ **Debug (F11)** trong STM32CubeIDE, mở cửa sổ **Window $\rightarrow$ Show View $\rightarrow$ Live Expressions**.
2. Thêm các biểu thức sau:
   - `g_uart2_rx_cb.buffer` (nhìn địa chỉ: `0x2000xxxx` $\rightarrow$ chứng minh nằm trong **48 KB SRAM nội** của STM32F103RCT6)
   - `g_uart2_rx_cb.pHead` (con trỏ ghi tăng trong `USART2_IRQHandler`)
   - `g_uart2_rx_cb.pTail` (con trỏ đọc tăng trong `App_MCU2_Loop`)
   - `g_uart2_rx_cb.pHead != g_uart2_rx_cb.pTail` (điều kiện kiểm tra có dữ liệu trong vùng đệm)
   - `g_uart2_rx_cb.total_rx_bytes` và `g_uart2_rx_cb.overflow_count`
   - `USART2->BRR` (chứng minh cấu hình thanh ghi baud rate theo đúng bước 6–7 trong PDF)
3. Bấm **Resume (F8)** và gửi lệnh từ điện thoại / ESP32 để thấy `pHead`, `pTail` di chuyển vòng tròn trong dải `0x2000xxxx`.
