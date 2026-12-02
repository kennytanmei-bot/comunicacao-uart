#ifndef AULA12_PROTOCOL_H
#define AULA12_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LINK_TURN_MS 5000U
#define LINK_QUIET_MS 250U
#define FRAME_TIMEOUT_MS 150U
#define FRAME_HEADER_SIZE 4U
#define FRAME_MAX_PAYLOAD 24U
#define FRAME_MAX_WIRE (1U + FRAME_HEADER_SIZE + FRAME_MAX_PAYLOAD + 1U)

struct link_button {
	uint32_t changed_at;
	bool sample;
	bool stable;
};

bool link_button_pressed(struct link_button *button, bool down, uint32_t now);
bool link_is_tx(bool role_b, uint32_t elapsed);
bool link_can_send(uint32_t elapsed, uint32_t silence);

enum frame_variant {
	FRAME_NORMAL,
	FRAME_CORRUPT,
	FRAME_TRUNCATED,
};

enum frame_result {
	FRAME_PENDING,
	FRAME_VALID,
	FRAME_INVALID,
};

struct frame_rx {
	char data[FRAME_HEADER_SIZE + FRAME_MAX_PAYLOAD];
	size_t used;
	bool active;
};

size_t frame_encode(const char *payload, enum frame_variant variant, char wire[FRAME_MAX_WIRE]);
enum frame_result frame_rx_feed(struct frame_rx *rx, char byte);
enum frame_result frame_rx_expire(struct frame_rx *rx, uint32_t silence);

#endif
