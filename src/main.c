#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include "protocol.h"

#define SAMPLE_MS 5U
#define SEND_INTERVAL_MS 100U
#define FAULT_INTERVAL_MS 1200U
#define RESULT_LED_MS 700U

static const struct device *const uart = DEVICE_DT_GET(DT_NODELABEL(uart0));
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_NODELABEL(sync_button), gpios);
static const struct gpio_dt_spec role = GPIO_DT_SPEC_GET(DT_NODELABEL(role_jumper), gpios);
static const struct gpio_dt_spec fault = GPIO_DT_SPEC_GET(DT_NODELABEL(fault_jumper), gpios);
static const struct gpio_dt_spec green = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec blue = GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios);
static const struct gpio_dt_spec red = GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios);

K_MSGQ_DEFINE(rx_bytes, sizeof(uint8_t), 64, 1);
static atomic_t last_activity;
static atomic_t rx_overrun;

static void receive_isr(const struct device *dev, void *user_data)
{
	uint8_t byte;
	ARG_UNUSED(user_data);
	if (!uart_irq_update(dev) || !uart_irq_rx_ready(dev)) {
		return;
	}
	while (uart_fifo_read(dev, &byte, 1) == 1) {
		atomic_set(&last_activity, k_uptime_get_32());
		if (k_msgq_put(&rx_bytes, &byte, K_NO_WAIT) != 0) {
			atomic_set(&rx_overrun, 1);
		}
	}
}

static void set_leds(bool g, bool b, bool r)
{
	gpio_pin_set_dt(&green, g);
	gpio_pin_set_dt(&blue, b);
	gpio_pin_set_dt(&red, r);
}

static int setup(void)
{
	if (!gpio_is_ready_dt(&button) || !gpio_is_ready_dt(&role) ||
	    !gpio_is_ready_dt(&fault) || !gpio_is_ready_dt(&green) ||
	    !gpio_is_ready_dt(&blue) || !gpio_is_ready_dt(&red) || !device_is_ready(uart)) {
		return -1;
	}
	if (gpio_pin_configure_dt(&button, GPIO_INPUT) != 0 ||
	    gpio_pin_configure_dt(&role, GPIO_INPUT) != 0 ||
	    gpio_pin_configure_dt(&fault, GPIO_INPUT) != 0 ||
	    gpio_pin_configure_dt(&green, GPIO_OUTPUT_INACTIVE) != 0 ||
	    gpio_pin_configure_dt(&blue, GPIO_OUTPUT_INACTIVE) != 0 ||
	    gpio_pin_configure_dt(&red, GPIO_OUTPUT_INACTIVE) != 0 ||
	    uart_irq_callback_user_data_set(uart, receive_isr, NULL) != 0) {
		return -1;
	}
	uart_irq_rx_enable(uart);
	return 0;
}

static uint32_t silence_ms(void)
{
	uint32_t received_at = (uint32_t)atomic_get(&last_activity);
	return k_uptime_get_32() - received_at;
}

static enum frame_result drain_rx(struct frame_rx *rx, bool receive)
{
	uint8_t byte;
	bool overflow = atomic_clear(&rx_overrun) != 0;
	enum frame_result result = FRAME_PENDING;

	if (overflow && receive) {
		rx->active = false;
		result = FRAME_INVALID;
	}
	while (k_msgq_get(&rx_bytes, &byte, K_NO_WAIT) == 0) {
		if (receive) {
			enum frame_result decoded = frame_rx_feed(rx, (char)byte);
			if (decoded != FRAME_PENDING) {
				result = decoded;
			}
		}
	}
	if (receive && frame_rx_expire(rx, silence_ms()) == FRAME_INVALID) {
		result = FRAME_INVALID;
	}
	return result;
}

static void send_frame(bool role_b, enum frame_variant variant)
{
	char wire[FRAME_MAX_WIRE];
	size_t size = frame_encode(role_b ? "OLA B" : "OLA A", variant, wire);
	for (size_t i = 0; i < size; ++i) {
		uart_poll_out(uart, (uint8_t)wire[i]);
	}
}

int main(void)
{
	if (setup() != 0) {
		return -1;
	}
	bool role_b = gpio_pin_get_dt(&role) > 0;
	bool inject = gpio_pin_get_dt(&fault) > 0;
	uint32_t interval = inject ? FAULT_INTERVAL_MS : SEND_INTERVAL_MS;
	const enum frame_variant cases[] = {FRAME_NORMAL, FRAME_CORRUPT, FRAME_TRUNCATED};
	struct link_button debounce = {0};
	struct frame_rx rx = {0};
	bool synchronized = false;
	uint32_t epoch = 0;
	uint32_t previous_turn = 0;
	uint32_t last_sent = 0;
	uint32_t result_at = 0;
	unsigned int next_case = 0;
	enum frame_result latest = FRAME_PENDING;

	while (true) {
		uint32_t now = k_uptime_get_32();
		bool restart = link_button_pressed(&debounce, gpio_pin_get_dt(&button) > 0, now);
		if (restart) {
			synchronized = true;
			epoch = now;
		}
		uint32_t elapsed = now - epoch;
		uint32_t turn = elapsed / LINK_TURN_MS;
		if (synchronized && (restart || turn != previous_turn)) {
			previous_turn = turn;
			last_sent = now - interval;
			next_case = 0;
			rx.active = false;
			latest = FRAME_PENDING;
			k_msgq_purge(&rx_bytes);
		}

		bool tx = synchronized && link_is_tx(role_b, elapsed);
		enum frame_result result = drain_rx(&rx, synchronized && !tx);
		if (result != FRAME_PENDING) {
			latest = result;
			result_at = now;
		}
		if (tx) {
			bool due = now - last_sent >= interval;
			bool listening = elapsed % LINK_TURN_MS < LINK_QUIET_MS;
			bool busy = due && !listening && !link_can_send(elapsed, silence_ms());
			set_leds(!busy, false, busy);
			if (due && !listening && !busy) {
				send_frame(role_b, cases[next_case]);
				last_sent = now;
				if (inject) {
					next_case = (next_case + 1U) % ARRAY_SIZE(cases);
				}
			}
		} else if (synchronized) {
			bool recent = now - result_at < RESULT_LED_MS;
			set_leds(recent && latest == FRAME_VALID, true,
				 recent && latest == FRAME_INVALID);
		}
		k_msleep(SAMPLE_MS);
	}
}
