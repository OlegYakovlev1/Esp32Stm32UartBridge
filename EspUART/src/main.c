#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "led_strip.h"

#define LED_PIN    GPIO_NUM_48
#define BUTTON_PIN GPIO_NUM_18

static led_strip_handle_t led_strip;
static QueueHandle_t button_evt_queue = NULL;

#define UART_NUM          UART_NUM_2
#define TXD_PIN           17
#define RXD_PIN           16
#define BUF_SIZE          1024

#define DEBOUNCE_MS       200

void init_led()
{
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_PIN,
        .max_leds = 1,
    };
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10 MHz
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
    led_strip_clear(led_strip);
}

void init_uart()
{
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };

    uart_param_config(UART_NUM, &uart_config);
    uart_set_pin(UART_NUM, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_NUM, BUF_SIZE * 2, 0, 0, NULL, 0);
}

// ISR: keep it minimal, just push the event to a queue for the task to handle.
static void IRAM_ATTR button_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t) arg;
    xQueueSendFromISR(button_evt_queue, &gpio_num, NULL);
}

void init_button()
{
    gpio_config_t btn_config = {
        .pin_bit_mask = (1ULL << BUTTON_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,      // idle HIGH, press pulls to GND
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,        // trigger on press (HIGH -> LOW)
    };
    gpio_config(&btn_config);

    button_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON_PIN, button_isr_handler, (void *) BUTTON_PIN);
}

// Reacts to our own button: tell the other board to toggle its LED.
void button_task(void *arg)
{
    uint32_t gpio_num;
    TickType_t last_press = 0;

    while (1) {
        if (xQueueReceive(button_evt_queue, &gpio_num, portMAX_DELAY)) {
            TickType_t now = xTaskGetTickCount();
            // software debounce: ignore bounces within DEBOUNCE_MS
            if ((now - last_press) < pdMS_TO_TICKS(DEBOUNCE_MS)) {
                continue;
            }
            last_press = now;

            const char *cmd = "TOGGLE\n";
            uart_write_bytes(UART_NUM, cmd, strlen(cmd));
            printf("Button pressed -> sent TOGGLE\n");
        }
    }
}

// Reacts to the other board's button: toggle our own RGB LED.
void uart_rx_task(void *arg)
{
    uint8_t data[BUF_SIZE];
    bool led_on = false;

    while (1) {
        int len = uart_read_bytes(UART_NUM, data, BUF_SIZE - 1, pdMS_TO_TICKS(100));
        if (len > 0) {
            data[len] = '\0';
            if (strstr((char *) data, "TOGGLE")) {
                led_on = !led_on;
                if (led_on) {
                    led_strip_set_pixel(led_strip, 0, 16, 0, 0); // index, R, G, B
                    led_strip_refresh(led_strip);
                } else {
                    led_strip_clear(led_strip);
                }
                printf("Received TOGGLE -> LED %s\n", led_on ? "ON" : "OFF");
            }
        }
    }
}

void app_main(void)
{
    init_led();
    init_uart();
    init_button();

    xTaskCreate(button_task, "button_task", 2048, NULL, 10, NULL);
    xTaskCreate(uart_rx_task, "uart_rx_task", 4096, NULL, 10, NULL);
}
