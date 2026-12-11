# TV gone

Firmware ESP32-S3 Super Mini: thu / phát tia hồng ngoại, lưu vào thẻ SD.

## Chân
| Thiết bị | Chân |
|---|---|
| SD CS / MOSI / CLK / MISO | 11 / 10 / 9 / 8 |
| Nút Up / Down / OK | 1 / 2 / 6 |
| OLED SDA / SCL | 12 / 13 |
| IR OUT (thu) / DAT (phát) | 5 / 4 |

## Build trên GitHub
1. Push repo lên GitHub (nhánh `main`).
2. Vào tab **Actions** → chạy **Build TV gone**.
3. Tải artifact **TV_gone_firmware**, lấy `TV_gone_merged.bin`.

## Nạp
Flash `TV_gone_merged.bin` tại địa chỉ `0x0`, ví dụ bằng
https://espressif.github.io/esptool-js/ (Chrome), hoặc:

    esptool.py --chip esp32s3 write_flash 0x0 TV_gone_merged.bin

Nếu board không nhận cổng: giữ nút BOOT rồi cắm USB.
