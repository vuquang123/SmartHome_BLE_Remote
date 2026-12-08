# Demo và vấn đáp

## 1. Kịch bản trình diễn
1. **Demo BLE $\rightarrow$ UART $\rightarrow$ Ngoại vi:** Dùng app **nRF Connect** (hoặc app Android) phát gói `53 48 4E 68 6F 6D 35 01 01 02 01 01` $\rightarrow$ ESP32 bắt gói BLE, gửi Frame UART $\rightarrow$ STM32 bật Relay 1/LED0, trả `CMD_ACK` kèm trạng thái về màn hình monitor ESP32.
2. **Chứng minh Circular Buffer trên SRAM (`pHead != pTail`):** Mở **Live Expressions** trên STM32CubeIDE theo dõi `g_uart2_rx_cb.buffer` (`0x2000xxxx`), `g_uart2_rx_cb.pHead`, `g_uart2_rx_cb.pTail`.
3. **Chứng minh chống nhiễu & CRC/NACK/Retry:** Trên monitor ESP32, nhấn phím **`e`** $\rightarrow$ ESP32 cố tình chèn 3 byte nhiễu + làm sai `CRC_L` ở lần gửi 1 $\rightarrow$ STM32 loại nhiễu, phát hiện sai CRC, trả `CMD_NACK (BAD_CRC)` $\rightarrow$ ESP32 tự động gửi lại lần 2 và nhận `CMD_ACK`.

## 2. Câu hỏi vấn đáp
1. **Vùng đệm vòng (`CircularBuffer_t`) do VĐK cấp hay do SRAM cấp?**
   - Ngoại vi phần cứng USART của STM32F103 chỉ có thanh ghi dữ liệu nhận `USART_DR` (nếu không đọc kịp byte trước khi byte sau tới sẽ bị lỗi Overrun `ORE`).
   - Vùng đệm vòng `g_uart2_rx_cb.buffer[256]` với con trỏ `pHead`, `pTail` là **vùng nhớ do lập trình viên khai báo và cấp phát trên SRAM nội** của STM32F103RCT6 (địa chỉ vùng `0x20000000–0x2000BFFF`).
2. **Tại sao phải kiểm tra `pHead != pTail`, và tại sao dùng từ khóa `volatile`?**
   - `pHead` chỉ được cập nhật trong ngắt `USART2_IRQHandler` khi có byte mới vào; `pTail` chỉ được cập nhật trong vòng lặp chính `App_MCU2_Loop()`. Khi `pHead == pTail` nghĩa là bộ đệm rỗng; khi `pHead != pTail` chắc chắn có dữ liệu chưa đọc nằm trong SRAM.
   - Từ khóa `volatile` buộc trình biên dịch không cache giá trị `pHead`, `pTail` vào thanh ghi CPU mà luôn đọc trực tiếp từ SRAM vì chúng bị thay đổi bất đồng bộ bởi ISR.
3. **Baud rate của STM32F103RCT6 được cấu hình theo thanh ghi như thế nào (theo PDF trang 4–5)?**
   - `USART2` (`0x40004400`) nằm trên bus **APB1** (`PCLK1 = 36 MHz` khi hệ thống chạy 72 MHz).
   - Công thức trong `uart_hw_stm32.c`: `USART2->BRR = (PCLK1 + baud/2) / baud = 36000000 / 115200 = 312.5 ≈ 313 (0x0139)`, tức `Mantissa = 19`, `Fraction = 9` (sai số ~0.16%, rất nhỏ so với ngưỡng cho phép trong tài liệu PDF).
4. **Tại sao có Header `0xAB 0xCD`, Trailer `0xE1 0xE2` và `CRC-16`?**
   - Theo **Figure 13** của tài liệu `uart-a-hardware-communication-protocol.pdf`, Header giúp đồng bộ đầu khung và loại bỏ byte rác trên đường dây; Trailer xác định đúng kết thúc payload; CRC-16 phát hiện sai bit ngẫu nhiên khi truyền để phía nhận trả `NACK` yêu cầu gửi lại.
