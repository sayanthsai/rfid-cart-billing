# RFID Cart Billing

Shopping cart that adds up the bill as RFID-tagged items are scanned and opens a UPI payment on the phone.

**Board:** ESP32 Dev Module

## Photos

![RFID Cart Billing photo](images/photo.png)

## Circuit diagram

![RFID Cart Billing circuit diagram](images/circuit.png)

## How it works

- Each tag is matched to an item and price in the code.
- The total shows on an OLED and on a web page.
- The Pay button opens the phone's UPI app with the total filled in.

## Wiring

| Part | Part pin | GPIO |
|---|---|---|
| RC522 RFID reader | SDA / SS | 5 |
| RC522 RFID reader | SCK | 18 |
| RC522 RFID reader | MISO | 19 |
| RC522 RFID reader | MOSI | 23 |
| OLED 128x64 | SDA | 26 |
| OLED 128x64 | SCL | 27 |

Also connect power and ground for every part.

## Libraries

Use the esp32 board package by Espressif, version 3.x.

Install these from the Arduino Library Manager:

- ESP Async WebServer (ESP32Async)
- Async TCP (ESP32Async)
- U8g2
- MFRC522v2

## Setup

1. Open [`rfid-cart-billing.ino`](rfid-cart-billing.ino) in the Arduino IDE and choose the board.
2. Replace these values in the code with your own:
   - `CHANGE_ME_1234` (the password for the network this device makes, at least 8 characters)
   - `YOUR_UPI_ID`
3. Upload the sketch and open the Serial Monitor to check that it starts.

## Notes

- Put your own tag numbers, prices and UPI ID in the code.
- The device does not check that the payment was completed.
