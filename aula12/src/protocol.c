#include "protocol.h"

#define DEBOUNCE_MS 25U

bool link_button_pressed(struct link_button *button, bool down, uint32_t now)
{
	if (down != button->sample) {
		button->sample = down;
		button->changed_at = now;
	}
	if (button->sample == button->stable || now - button->changed_at < DEBOUNCE_MS) {
		return false;
	}
	button->stable = button->sample;
	return button->stable;
}

bool link_is_tx(bool role_b, uint32_t elapsed)
{
	bool second_turn = (elapsed / LINK_TURN_MS) % 2U == 1U;
	return second_turn == role_b;
}

bool link_can_send(uint32_t elapsed, uint32_t silence)
{
	return elapsed % LINK_TURN_MS >= LINK_QUIET_MS && silence >= LINK_QUIET_MS;
}

static bool valid_text(char byte)
{
	return byte >= ' ' && byte <= '~' && byte != '@';
}

static uint8_t crc_byte(uint8_t crc, uint8_t byte)
{
	crc ^= byte;
	for (unsigned int bit = 0; bit < 8; ++bit) {
		if ((crc & 0x80U) != 0U) {
			crc = (uint8_t)((crc << 1) ^ 0x07U);
		} else {
			crc = (uint8_t)(crc << 1);
		}
	}
	return crc;
}

static uint8_t frame_crc(const char *text, size_t length)
{
	uint8_t crc = crc_byte(0, (uint8_t)length);
	for (size_t i = 0; i < length; ++i) {
		crc = crc_byte(crc, (uint8_t)text[i]);
	}
	return crc;
}

size_t frame_encode(const char *payload, enum frame_variant variant, char wire[FRAME_MAX_WIRE])
{
	static const char hex[] = "0123456789ABCDEF";
	size_t length = 0;
	while (payload[length] != '\0') {
		if (length == FRAME_MAX_PAYLOAD || !valid_text(payload[length])) {
			return 0;
		}
		++length;
	}
	if (length == 0) {
		return 0;
	}

	uint8_t crc = frame_crc(payload, length);
	wire[0] = '@';
	wire[1] = hex[length >> 4];
	wire[2] = hex[length & 0x0f];
	wire[3] = hex[crc >> 4];
	wire[4] = hex[crc & 0x0f];
	size_t used = 1 + FRAME_HEADER_SIZE;

	for (size_t i = 0; i < length; ++i) {
		wire[used++] = payload[i];
	}
	if (variant == FRAME_TRUNCATED) {
		return used - 1;
	}
	if (variant == FRAME_CORRUPT) {
		char *first = &wire[1 + FRAME_HEADER_SIZE];
		*first = *first == 'X' ? 'Y' : 'X';
	}
	wire[used++] = '\n';
	return used;
}

static int hex_digit(char digit)
{
	if (digit >= '0' && digit <= '9') {
		return digit - '0';
	}
	if (digit >= 'A' && digit <= 'F') {
		return digit - 'A' + 10;
	}
	return -1;
}

static int hex_byte(const char *text)
{
	int high = hex_digit(text[0]);
	int low = hex_digit(text[1]);
	if (high < 0 || low < 0) {
		return -1;
	}
	return 16 * high + low;
}

static bool frame_is_valid(const struct frame_rx *rx)
{
	if (rx->used <= FRAME_HEADER_SIZE) {
		return false;
	}
	size_t length = rx->used - FRAME_HEADER_SIZE;
	const char *payload = &rx->data[FRAME_HEADER_SIZE];
	return hex_byte(rx->data) == (int)length &&
	       hex_byte(&rx->data[2]) == frame_crc(payload, length);
}

enum frame_result frame_rx_feed(struct frame_rx *rx, char byte)
{
	if (byte == '@') {
		rx->used = 0;
		rx->active = true;
		return FRAME_PENDING;
	}
	if (!rx->active) {
		return FRAME_PENDING;
	}
	if (byte == '\n') {
		rx->active = false;
		return frame_is_valid(rx) ? FRAME_VALID : FRAME_INVALID;
	}
	if (rx->used == sizeof(rx->data) || !valid_text(byte)) {
		rx->active = false;
		return FRAME_INVALID;
	}
	rx->data[rx->used++] = byte;
	return FRAME_PENDING;
}

enum frame_result frame_rx_expire(struct frame_rx *rx, uint32_t silence)
{
	if (rx->active && silence >= FRAME_TIMEOUT_MS) {
		rx->active = false;
		return FRAME_INVALID;
	}
	return FRAME_PENDING;
}
