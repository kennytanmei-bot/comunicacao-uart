#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "protocol.h"

static void test_sync(void)
{
	struct link_button button = {0};
	assert(!link_button_pressed(&button, true, 10));
	assert(!link_button_pressed(&button, false, 20));
	assert(!link_button_pressed(&button, true, 25));
	assert(!link_button_pressed(&button, true, 49));
	assert(link_button_pressed(&button, true, 50));
	assert(!link_button_pressed(&button, true, 500));
	assert(!link_button_pressed(&button, false, 510));
	assert(!link_button_pressed(&button, false, 535));
	assert(!link_button_pressed(&button, true, 7475));
	assert(link_button_pressed(&button, true, 7500));
	const uint32_t samples[] = {0, 4999, 5000, 9999, 10000};
	const bool first_role_tx[] = {true, true, false, false, true};

	for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
		assert(link_is_tx(false, samples[i]) == first_role_tx[i]);
		assert(link_is_tx(true, samples[i]) != first_role_tx[i]);
	}
	/* Um novo toque zera o tempo decorrido em ambas as placas. */
	uint32_t new_epoch = 7500;
	assert(link_is_tx(false, 7500 - new_epoch));
	assert(!link_is_tx(true, 7500 - new_epoch));
	puts("CT1 PASS - papeis opostos, troca a cada 5 s e reinicio do ciclo");
}

static void test_collision(void)
{
	assert(!link_can_send(249, 1000));
	assert(!link_can_send(250, 249));
	assert(link_can_send(250, 250));
	assert(!link_can_send(5000, 1000));
	assert(!link_can_send(6100, 100));
	assert(link_can_send(6250, 250));
	puts("CT2 PASS - escuta inicial, adiamento e retomada apos silencio");
}

static enum frame_result feed(struct frame_rx *rx, const char *wire, size_t size)
{
	enum frame_result result = FRAME_PENDING;

	for (size_t i = 0; i < size; ++i) {
		result = frame_rx_feed(rx, wire[i]);
	}
	return result;
}

static void test_integrity(void)
{
	struct frame_rx rx = {0};
	char wire[FRAME_MAX_WIRE];
	size_t size = frame_encode("OLA A", FRAME_NORMAL, wire);

	assert(size == 11 && memcmp(wire, "@0585OLA A\n", size) == 0);
	assert(feed(&rx, wire, size) == FRAME_VALID);
	size_t changed = frame_encode("OLA A", FRAME_CORRUPT, wire);
	assert(changed == size);
	assert(feed(&rx, wire, changed) == FRAME_INVALID);

	size_t shorter = frame_encode("OLA A", FRAME_TRUNCATED, wire);
	assert(shorter == size - 2);
	assert(feed(&rx, wire, shorter) == FRAME_PENDING);
	assert(frame_rx_expire(&rx, 149) == FRAME_PENDING);
	assert(frame_rx_expire(&rx, 150) == FRAME_INVALID);
	assert(frame_rx_expire(&rx, 151) == FRAME_PENDING);
	assert(feed(&rx, "@0585OLA\n", 9) == FRAME_INVALID);
	assert(feed(&rx, "@GG000\n", 7) == FRAME_INVALID);
	assert(frame_encode("", FRAME_NORMAL, wire) == 0);
	assert(frame_encode("@", FRAME_NORMAL, wire) == 0);
	assert(frame_encode("1234567890123456789012345", FRAME_NORMAL, wire) == 0);
	assert(frame_rx_feed(&rx, '@') == FRAME_PENDING);
	for (size_t i = 0; i < FRAME_HEADER_SIZE + FRAME_MAX_PAYLOAD; ++i) {
		assert(frame_rx_feed(&rx, '0') == FRAME_PENDING);
	}
	assert(frame_rx_feed(&rx, '0') == FRAME_INVALID);
	assert(feed(&rx, "@05", 3) == FRAME_PENDING);
	size = frame_encode("OLA A", FRAME_NORMAL, wire);
	assert(feed(&rx, wire, size) == FRAME_VALID);
	puts("CT3 PASS - CRC, tamanho, timeout, limite e recuperacao do quadro");
}

int main(int argc, char **argv)
{
	if (argc == 1) {
		test_sync();
		test_collision();
		test_integrity();
		puts("REGRESSAO PASS - os tres requisitos seguem funcionando juntos");
	} else if (argc == 2 && strcmp(argv[1], "sync") == 0) {
		test_sync();
	} else if (argc == 2 && strcmp(argv[1], "collision") == 0) {
		test_collision();
	} else if (argc == 2 && strcmp(argv[1], "integrity") == 0) {
		test_integrity();
	} else {
		fputs("Uso: protocol_test [sync|collision|integrity]\n", stderr);
		return 2;
	}
	return 0;
}
