# SmartHome BLE Remote

Điều khiển hai kênh Relay/LED, PWM và Servo SG90 từ điện thoại Android. App phát lệnh BLE Advertising, ESP32 nhận lệnh và chuyển thành khung UART cho STM32F103RCT6.

```text
Android ── BLE Advertising ──▶ ESP32 ── UART 115200 8N1 ──▶ STM32F103RCT6
                                     ◀── UART ACK/NACK ─── Relay, PWM, Servo
```

## Cấu trúc dự án

| Thư mục | Nội dung |
| --- | --- |
| [`android_ble_remote/`](android_ble_remote/) | App Android Java, script build APK và preset nRF Connect |
| [`mcu1_esp32_idf/`](mcu1_esp32_idf/) | Firmware ESP32 dùng ESP-IDF 6.1, NimBLE và UART2 |
| [`mcu2_stm32f103rct6/`](mcu2_stm32f103rct6/) | Mã nguồn STM32 và hướng dẫn tạo project CubeIDE |
| [`common/`](common/) | Bộ đệm vòng và giao thức đóng khung UART |
| [`tools/`](tools/) | Tạo gói HEX, kiểm thử giao thức và tạo báo cáo |
| [`docs/`](docs/) | Kiến trúc, sơ đồ chân, kịch bản demo và báo cáo |

## Bắt đầu sau khi clone

Trên Windows, chọn đường dẫn đơn giản như `C:\dev\smarthome-ble`. Ký tự `&` trong đường dẫn có thể làm Ninja của ESP-IDF lỗi. Giữ các thư mục trong cùng một checkout vì project ESP32 dùng mã trong `common/`.

### 1. Kiểm thử trên máy tính

Cần Python 3.10+ và GCC hoặc MinGW-w64 nếu chạy bài kiểm thử C. Chạy các lệnh dưới đây từ thư mục gốc.

```powershell
python tools/frame_builder.py --self-test

New-Item -ItemType Directory -Path build -Force | Out-Null
gcc -std=c11 -Wall -Wextra -Werror -DUNIT_TEST_HOST `
  -I common -I mcu2_stm32f103rct6/Core/Inc `
  tools/test_protocol_and_cb.c common/circular_buffer.c common/uart_frame_protocol.c `
  mcu2_stm32f103rct6/Core/Src/app_mcu2.c `
  mcu2_stm32f103rct6/Core/Src/uart_hw_stm32.c `
  mcu2_stm32f103rct6/Core/Src/smart_device_stm32.c `
  -o build/test_protocol_and_cb.exe
if ($LASTEXITCODE -eq 0) { .\build\test_protocol_and_cb.exe }
```

Bài kiểm thử C chạy bộ đệm vòng, CRC và nhận lệnh qua mô phỏng thanh ghi STM32. Bạn có thể chạy các kiểm thử này trước khi cắm mạch.

### 2. Build app Android

1. Cài **JDK 17**, **Android SDK Platform 35** và **Build-Tools 35.0.0**. Cài thêm Android SDK Platform-Tools nếu dùng ADB.
2. PowerShell tìm JDK qua `JAVA_HOME` hoặc `javac.exe` trên `PATH`. SDK được tìm lần lượt qua `ANDROID_HOME`, `ANDROID_SDK_ROOT` và thư mục Android SDK mặc định của Windows. Có thể chỉ định `-JdkBin`, `-BuildTools` và `-AndroidJar` nếu đặt công cụ ở vị trí khác.
3. Từ thư mục gốc, chạy script để tạo APK.

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\android_ble_remote\build_apk.ps1
   ```

4. Mở file `android_ble_remote/SmartHome_BLE_Remote_Pixel6.apk` trên điện thoại. Nếu dùng ADB, cài APK bằng lệnh dưới đây.

   ```powershell
   adb install -r .\android_ble_remote\SmartHome_BLE_Remote_Pixel6.apk
   ```

App hỗ trợ Android 8+ trên thiết bị có khả năng phát BLE Advertising. Trên Android 12+, cấp quyền **Thiết bị ở gần** khi mở app. Script ký bằng khóa debug cục bộ. Các lần cài cập nhật cần dùng cùng khóa ký. Git bỏ qua APK và keystore. Khi nhóm cần chia sẻ bản cài sẵn, dùng mục Releases của kho lưu trữ.

Nếu chỉ muốn phát thử một gói BLE, dùng [preset nRF Connect](android_ble_remote/NRF_CONNECT_PRESETS.md).

### 3. Build và nạp ESP32

Mở terminal của **ESP-IDF 6.1** và chạy các lệnh dưới đây từ thư mục gốc của checkout.

```powershell
Set-Location mcu1_esp32_idf
idf.py set-target esp32
idf.py build
idf.py -p COMx flash monitor
```

Thay `COMx` bằng cổng của ESP32. ESP-IDF tạo `sdkconfig` cục bộ từ [`sdkconfig.defaults`](mcu1_esp32_idf/sdkconfig.defaults). Khi cần chia sẻ thay đổi cấu hình với nhóm, cập nhật file defaults.

Nếu ESP-IDF bị kẹt ở bước biên dịch khi dùng ccache trên Windows, chạy `idf.py --no-ccache build`.

### 4. Build và nạp STM32F103RCT6

Cần **STM32CubeIDE**, gói **STM32CubeF1** và **ST-Link** để nạp. Tạo project cho đúng MCU, cấu hình clock, chép mã trong `Core/` và thêm hai hàm gọi vào `main.c` theo [hướng dẫn CubeIDE](mcu2_stm32f103rct6/HUONG_DAN_CUBEIDE.md). Mã STM32 trong repo là phần tích hợp vào project do CubeIDE sinh.

## Đấu nối và chạy thử

- App và firmware ESP32 phải cùng dùng ID BLE `Nhom5`. Cài APK mới và nạp lại ESP32 khi nâng cấp từ định dạng gói cũ.
- Xem [sơ đồ chân và định dạng gói BLE/UART](docs/ARCHITECTURE.md) trước khi nối ESP32 với STM32.
- Bật Relay 1, đặt PWM 50% và Servo 90°. Mở **Debug → Mở gói HEX** để xem payload BLE và khung UART dự kiến. Sau khi bấm **Hỏi trạng thái**, xem ACK và trạng thái thực tế ở log ESP32.
- Xem [kịch bản demo và cách quan sát bộ đệm vòng](docs/DEMO.md) hoặc [báo cáo kiến trúc](docs/Bao_Cao_Kien_Truc_va_Phuong_An_Thuc_Hien.docx).

## Làm việc cùng nhóm

Tách nhánh theo thay đổi, ví dụ `feat/servo-control` hoặc `fix/uart-timeout`. Chạy các kiểm thử liên quan trước khi mở yêu cầu gộp vào `main`. Đặt tên commit mô tả một thay đổi, ví dụ `docs: add STM32 setup steps`.

Khi sửa bộ đệm vòng hoặc giao thức UART, cập nhật `common/` và đồng bộ bốn tệp tương ứng trong `mcu2_stm32f103rct6/Core/` để project CubeIDE dùng cùng phiên bản.
