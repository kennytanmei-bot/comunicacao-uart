#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "uart_adapter.h"

#define PERIOD_MS 5000
#define RX_IDLE_US 3000
#define RX_BUFFER_SIZE 32
#define DUMP_WIDTH 16

static const struct device *uart;
static uint8_t rx_buffers[2][RX_BUFFER_SIZE];
static uint8_t next_rx_buffer;
static bool tx_aborted;
static struct {
	uint8_t bytes[128];
	size_t length;
	size_t discarded;
	int error;
} capture;
K_SEM_DEFINE(tx_done, 0, 1);
K_SEM_DEFINE(rx_disabled, 0, 1);

static void uart_event(const struct device *dev, struct uart_event *event, void *user_data)
{
	ARG_UNUSED(user_data);

	switch (event->type) {
	case UART_TX_DONE:
	case UART_TX_ABORTED:
		tx_aborted = event->type == UART_TX_ABORTED;
		k_sem_give(&tx_done);
		break;
	case UART_RX_BUF_REQUEST: {
		int result = uart_rx_buf_rsp(dev, rx_buffers[next_rx_buffer], RX_BUFFER_SIZE);

		if (result == 0) {
			next_rx_buffer ^= 1U;
		} else {
			capture.error = result;
		}
		break;
	}
	case UART_RX_RDY: {
		size_t count = MIN(event->data.rx.len, sizeof(capture.bytes) - capture.length);

		memcpy(capture.bytes + capture.length, event->data.rx.buf + event->data.rx.offset,
		       count);
		capture.length += count;
		capture.discarded += event->data.rx.len - count;
		break;
	}
	case UART_RX_STOPPED:
		capture.error = event->data.rx_stop.reason;
		break;
	case UART_RX_DISABLED:
		k_sem_give(&rx_disabled);
		break;
	case UART_RX_BUF_RELEASED:
		break;
	}
}

static int send_text(const char *text)
{
	int result = uart_tx(uart, (const uint8_t *)text, strlen(text), SYS_FOREVER_US);

	if (result != 0) {
		return result;
	}
	k_sem_take(&tx_done, K_FOREVER);
	return tx_aborted ? -EIO : 0;
}

static int send_rx_capture(void)
{
	static const char hex[] = "0123456789ABCDEF";
	char line[80];

	snprintk(line, sizeof(line), "[RX_DADOS] bytes=%zu descartados=%zu erro=%d\r\n",
		 capture.length, capture.discarded, capture.error);
	int result = send_text(line);

	for (size_t offset = 0; result == 0 && offset < capture.length; offset += DUMP_WIDTH) {
		size_t count = MIN(DUMP_WIDTH, capture.length - offset);
		size_t pos = 0;

		memcpy(line, "[HEX]", 5);
		pos += 5;
		for (size_t i = 0; i < count; ++i) {
			uint8_t byte = capture.bytes[offset + i];

			line[pos++] = ' ';
			line[pos++] = hex[byte >> 4];
			line[pos++] = hex[byte & 15];
		}
		memcpy(line + pos, " |", 2);
		pos += 2;
		for (size_t i = 0; i < count; ++i) {
			uint8_t byte = capture.bytes[offset + i];

			line[pos++] = byte >= 32 && byte <= 126 ? byte : '.';
		}
		memcpy(line + pos, "|\r\n", 4);
		result = send_text(line);
	}
	return result;
}

static int send_burst(uint32_t cycle, int64_t start_time, bool had_rx)
{
	char line[80];
	unsigned int packet_count = (cycle - 1U) % 4U + 1U;

	snprintk(line, sizeof(line), "[TX] ciclo=%" PRIu32 " t_ms=%" PRId64 " pacotes=%u\r\n",
		 cycle, k_uptime_get() - start_time, packet_count);
	int result = send_text(line);

	for (unsigned int packet = 1; result == 0 && packet <= packet_count; ++packet) {
		snprintk(line, sizeof(line), "[PACOTE] ciclo=%" PRIu32 " indice=%u/%u\r\n",
			 cycle, packet, packet_count);
		result = send_text(line);
	}
	if (result == 0 && had_rx) {
		result = send_rx_capture();
	}
	return result;
}

static int set_rx_window(bool open, int64_t start_time)
{
	char line[64];

	snprintk(line, sizeof(line), "[RX] %s t_ms=%" PRId64 "\r\n",
		 open ? "ABERTO" : "FECHADO", k_uptime_get() - start_time);
	int result = send_text(line);

	if (result == 0 && open) {
		memset(&capture, 0, sizeof(capture));
		next_rx_buffer = 1;
		result = uart_rx_enable(uart, rx_buffers[0], RX_BUFFER_SIZE, RX_IDLE_US);
	}
	return result;
}

static int run(void)
{
	int64_t start_time = k_uptime_get();
	int64_t deadline = start_time + PERIOD_MS;
	bool rx_open = false;
	uint32_t cycle = 1;
	int result = send_text("[BOOT] UART Async API FRDM-KL25Z\r\n");

	if (result == 0) {
		result = set_rx_window(false, start_time);
	}
	while (result == 0) {
		k_sleep(K_TIMEOUT_ABS_MS(deadline));
		if (rx_open) {
			result = uart_rx_disable(uart);
			if (result != 0 && result != -EFAULT) {
				return result;
			}
			k_sem_take(&rx_disabled, K_FOREVER);
		}

		result = send_burst(cycle, start_time, rx_open);
		if (result == 0) {
			rx_open = !rx_open;
			result = set_rx_window(rx_open, start_time);
		}
		++cycle;
		deadline += PERIOD_MS;
	}
	return result;
}

int main(void)
{
	uart = AULA10_UART_ASYNC;
	if (!device_is_ready(uart) || uart_callback_set(uart, uart_event, NULL) != 0) {
		return -1;
	}

	int result = run();
	char error[40];

	snprintk(error, sizeof(error), "[ERRO] UART codigo=%d\r\n", result);
	(void)send_text(error);
	return result;
}
