# Esp32Stm32UartBridge

A learning project for two-way communication between two microcontrollers over UART.
Each board has a button and an LED. **Pressing the button on one board toggles the LED on the other.**

| Action | Result |
|--------|--------|
| Button on **ESP32** (GPIO18) | toggles the RGB LED on **STM32** |
| Button on **STM32** (PB0) | toggles the RGB LED on **ESP32** |

## Repository layout

```
/
├── EspUART/    # ESP32-S3 firmware (PlatformIO + ESP-IDF)
├── StmUART/    # STM32F401 firmware (STM32CubeIDE + HAL)
└── README.md
```

## Hardware

| | ESP32 | STM32 |
|---|---|---|
| Board | ESP32-S3-WROOM (N16R8) | STM32F401CCU6 "Black Pill" |
| LED | WS2812 RGB on GPIO48 | onboard LED on PC13 (active-low) |
| Button | GPIO18 (interrupt, NEGEDGE) | PB0 (EXTI0, falling edge) |
| UART | UART2: TX=GPIO17, RX=GPIO16 | USART1: TX=PA9, RX=PA10 |
| Baud rate | 115200 | 115200 |

## Wiring

UART is cross-connected and the ground is shared:

```
   ESP32                 STM32
  GPIO17 (TX)  ───────►  PA10 (RX)
  GPIO16 (RX)  ◄───────  PA9  (TX)
     GND       ───────   GND
```

> ⚠️ A common ground between the boards is mandatory, otherwise UART will not work.

The buttons are 3-pin modules (power / signal / ground). The current code assumes **active-low** (pressing pulls the line to GND). If your module is active-high, switch the interrupt edge to rising and the pull resistor to pull-down (see the comments in the code).

## Protocol

A simple text protocol over UART:

- on a button press the board sends the string `TOGGLE\n`;
- on receiving `TOGGLE` the board toggles its LED.

## Build & flash

### ESP32 (PlatformIO)

```sh
cd EspUART
pio run            # build (the led_strip component is fetched automatically)
pio run -t upload  # flash
pio device monitor # serial log (115200)
```

### STM32 (STM32CubeIDE)

Open the `StmUART` folder as a project in STM32CubeIDE → Build → Run/Debug (ST-Link).

## Implementation notes

- **ESP32:** the RGB LED is an addressable WS2812, driven through the `espressif/led_strip` component (RMT), not a plain `gpio_set_level`. The logic is split into two FreeRTOS tasks: button handling (via a queue fed from the ISR) and UART reception.
- **STM32:** the button is handled via an EXTI interrupt with software debounce (200 ms); UART reception runs in the main loop with byte-by-byte parsing until `\n`.
