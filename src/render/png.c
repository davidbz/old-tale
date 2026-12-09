#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "render/sheet.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

static const uint32_t k_byte_bits = 8U;
static const uint32_t k_crc_seed = 0xffffffffU;
static const uint32_t k_crc_polynomial = 0xedb88320U;
static const uint8_t k_signature[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
static const char *const k_color_space_chunks[] = { "gAMA", "sRGB", "iCCP", "cHRM" };

enum {
	LENGTH_BYTES = 4,
	TYPE_BYTES = 4,
	CRC_BYTES = 4,
	HEADER_BYTES = LENGTH_BYTES + TYPE_BYTES,
	RGB_BYTES = 3,
	MAX_COLORS = 256,
	IHDR_BYTES = 13,
	IHDR_BIT_DEPTH = 8,
	IHDR_COLOR_TYPE = 9,
	IHDR_COMPRESSION = 10,
	IHDR_FILTER = 11,
	IHDR_INTERLACE = 12,
	INDEXED_BIT_DEPTH = 8,
	INDEXED_COLOR_TYPE = 3,
	DEFAULT_METHOD = 0,
	TRANSPARENT_ALPHA = 0,
	OPAQUE_ALPHA = 255,
};

typedef struct chunk {
	const uint8_t *type;
	const uint8_t *data;
	uint32_t length;
} chunk;

typedef struct walk {
	int32_t colors;
	bool has_alpha;
} walk;

static uint32_t read_be32(const uint8_t *bytes)
{
	uint32_t value = 0;
	for (int32_t i = 0; i < LENGTH_BYTES; i++) {
		value = (value << k_byte_bits) | (uint32_t)bytes[i];
	}
	return value;
}

static uint32_t crc32(const uint8_t *bytes, size_t size)
{
	uint32_t crc = k_crc_seed;
	for (size_t i = 0; i < size; i++) {
		crc ^= bytes[i];
		for (uint32_t bit = 0; bit < k_byte_bits; bit++) {
			const uint32_t low_bit_mask = 0U - (crc & 1U);
			crc = (crc >> 1U) ^ (k_crc_polynomial & low_bit_mask);
		}
	}
	return crc ^ k_crc_seed;
}

static bool is_type(const chunk *c, const char *type)
{
	return (bool)(memcmp(c->type, type, TYPE_BYTES) == 0);
}

static OT_MUST_USE ot_err next_chunk(const uint8_t *png, size_t size, size_t *at, chunk *out)
{
	const size_t room = size - *at;
	if (room < HEADER_BYTES + CRC_BYTES) {
		return OT_ERR_SHEET_PNG_FORMAT;
	}
	const uint8_t *start = png + *at;
	const uint32_t length = read_be32(start);
	if (length > room - HEADER_BYTES - CRC_BYTES) {
		return OT_ERR_SHEET_PNG_FORMAT;
	}
	if (crc32(start + LENGTH_BYTES, TYPE_BYTES + (size_t)length) != read_be32(start + HEADER_BYTES + length)) {
		return OT_ERR_SHEET_PNG_CRC;
	}
	*out = (chunk){ .type = start + LENGTH_BYTES, .data = start + HEADER_BYTES, .length = length };
	*at += HEADER_BYTES + (size_t)length + CRC_BYTES;
	return OT_OK;
}

static OT_MUST_USE ot_err check_header(const chunk *c)
{
	if (!is_type(c, "IHDR") || c->length != IHDR_BYTES) {
		return OT_ERR_SHEET_PNG_CHUNK;
	}
	const uint8_t *field = c->data;
	const bool indexed =
		(bool)(field[IHDR_BIT_DEPTH] == INDEXED_BIT_DEPTH && field[IHDR_COLOR_TYPE] == INDEXED_COLOR_TYPE);
	const bool default_methods = (bool)(field[IHDR_COMPRESSION] == DEFAULT_METHOD &&
		field[IHDR_FILTER] == DEFAULT_METHOD && field[IHDR_INTERLACE] == DEFAULT_METHOD);
	return indexed && default_methods ? OT_OK : OT_ERR_SHEET_PNG_FORMAT;
}

static OT_MUST_USE ot_err read_palette(walk *w, const chunk *c)
{
	if (w->colors != 0 || c->length == 0 || c->length % RGB_BYTES != 0 || c->length > MAX_COLORS * RGB_BYTES) {
		return OT_ERR_SHEET_PNG_PALETTE;
	}
	w->colors = (int32_t)(c->length / RGB_BYTES);
	return OT_OK;
}

static OT_MUST_USE ot_err read_alpha(walk *w, const chunk *c)
{
	if (w->colors == 0 || w->has_alpha || c->length == 0 || c->length > (uint32_t)w->colors ||
		c->data[0] != TRANSPARENT_ALPHA) {
		return OT_ERR_SHEET_PNG_PALETTE;
	}
	for (uint32_t i = 1; i < c->length; i++) {
		if (c->data[i] != OPAQUE_ALPHA) {
			return OT_ERR_SHEET_PNG_PALETTE;
		}
	}
	w->has_alpha = true;
	return OT_OK;
}

static OT_MUST_USE ot_err read_chunk(walk *w, const chunk *c)
{
	for (int32_t i = 0; i < COUNT(k_color_space_chunks); i++) {
		if (is_type(c, k_color_space_chunks[i])) {
			return OT_ERR_SHEET_PNG_CHUNK;
		}
	}
	if (is_type(c, "IHDR")) {
		return OT_ERR_SHEET_PNG_CHUNK;
	}
	if (is_type(c, "PLTE")) {
		return read_palette(w, c);
	}
	if (is_type(c, "tRNS")) {
		return read_alpha(w, c);
	}
	if (is_type(c, "IDAT") && !w->has_alpha) {
		return OT_ERR_SHEET_PNG_PALETTE;
	}
	return OT_OK;
}

ot_err ren_png_check(const uint8_t *png, size_t size, int32_t *colors)
{
	if (size < sizeof k_signature || memcmp(png, k_signature, sizeof k_signature) != 0) {
		return OT_ERR_SHEET_PNG_FORMAT;
	}
	size_t at = sizeof k_signature;
	chunk c = { 0 };
	ot_err err = next_chunk(png, size, &at, &c);
	err = err == OT_OK ? check_header(&c) : err;
	walk w = { 0 };
	bool ended = false;
	while (err == OT_OK && !ended) {
		err = next_chunk(png, size, &at, &c);
		ended = (bool)(err == OT_OK && is_type(&c, "IEND"));
		err = err == OT_OK && !ended ? read_chunk(&w, &c) : err;
	}
	if (err != OT_OK) {
		return err;
	}
	if (c.length != 0 || at != size) {
		return OT_ERR_SHEET_PNG_CHUNK;
	}
	if (!w.has_alpha) {
		return OT_ERR_SHEET_PNG_PALETTE;
	}
	*colors = w.colors;
	return OT_OK;
}
