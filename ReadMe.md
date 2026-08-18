# Sonoff Basic R2 irrigation controller

This project is a Sonoff Basic R2 based irrigation relay controller. It turns on a relay for a specified duration at a specified interval. The device can modify its settings from its own WiFi access point, and stores the configuration in EEPROM so it persists after reboot.

## WiFi and configuration interface

You can switch the device to configuration mode by pressing the onboard button. It starts a wifi Acess Point with a web interface,

- WiFi name: `Ontozo-Vezerlo`
- Password: `ontozo1234`
- Configuration page: `http://192.168.4.1`

When you connect to this network, the configuration page can be opened in a browser. From there, you can change:

- `interval` = irrigation interval in minutes
- `duration` = irrigation duration in seconds

The changes are saved immediately and take effect right away.

## Operation modes

### Control mode

- The relay switches on for "durationSeconds" once every
    "intervalMinutes", for as long as the device is powered.
- The status LED blinks 200 ms on, every 5 s.
- The device boots up to this mode, so this is the default mode.

### Configuration mode (toggled with the onboard button)

- The device starts its own WiFi access point and hosts a page where
    intervalMinutes and durationSeconds can be changed and saved to
    EEPROM (loaded again automatically on every boot).
- The irrigation schedule keeps running exactly as in control mode,
    and immediately uses newly saved values.
- The status LED blinks 500 ms on, every 2 s.

## Flashing notes

Target: Sonoff Basic R2 (V1.3) — ESP8285, flashed via CH340 USB-serial adapter (The target configuration is in the `platformio.ini`)

- Wire the CH340 adapter to the soldered pins: 3V3, GND, TX->RX, RX->TX.
- Hold the Sonoff's onboard button while powering it on (while connecting it to the computer or while pressing reset) to force the module into UART bootloader mode before uploading.
- Upload the code by pressing the `Upload` button under `PlatformIO/esp8285/General`
