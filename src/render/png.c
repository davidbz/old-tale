#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "render/sheet.h"

static const uint32_t k_byte_bits = 8U;
static const uint8_t k_signature[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };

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
	INDEXED_BIT_DEPTH = 8,
	INDEXED_COLOR_TYPE = 3,
};

static uint32_t read_be32(const uint8_t *bytes)
{
	uint32_t value = 0;
	for (int32_t i = 0; i < LENGTH_BYTES; i++) {
		value = (value << k_byte_bits) | (uint32_t)bytes[i];
	}
	return value;
}

static bool is_type(const uint8_t *chunk, const char *type)
{
	return (bool)(memcmp(chunk + LENGTH_BYTES, type, TYPE_BYTES) == 0);
}

static bool has_indexed_header(const uint8_t *png, size_t size)
{
	if (size < sizeof k_signature + HEADER_BYTES + IHDR_BYTES || memcmp(png, k_signature, sizeof k_signature) != 0) {
		return false;
	}
	const uint8_t *header = png + sizeof k_signature;
	return (bool)(is_type(header, "IHDR") && read_be32(header) == IHDR_BYTES &&
		header[HEADER_BYTES + IHDR_BIT_DEPTH] == INDEXED_BIT_DEPTH &&
		header[HEADER_BYTES + IHDR_COLOR_TYPE] == INDEXED_COLOR_TYPE);
}

ot_err ren_png_palette_size(const uint8_t *png, size_t size, int32_t *out)
{
	if (!has_indexed_header(png, size)) {
		return OT_ERR_SHEET_PNG_FORMAT;
	}
	size_t at = sizeof k_signature;
	while (size - at >= HEADER_BYTES) {
		const uint8_t *chunk = png + at;
		const uint32_t length = read_be32(chunk);
		if (is_type(chunk, "IDAT") || is_type(chunk, "IEND")) {
			return OT_ERR_SHEET_PNG_PALETTE;
		}
		if (is_type(chunk, "PLTE")) {
			if (length == 0 || length % RGB_BYTES != 0 || length > MAX_COLORS * RGB_BYTES) {
				return OT_ERR_SHEET_PNG_PALETTE;
			}
			*out = (int32_t)(length / RGB_BYTES);
			return OT_OK;
		}
		const size_t room = size - at - HEADER_BYTES;
		if (room < CRC_BYTES || length > room - CRC_BYTES) {
			return OT_ERR_SHEET_PNG_FORMAT;
		}
		at += HEADER_BYTES + (size_t)length + CRC_BYTES;
	}
	return OT_ERR_SHEET_PNG_PALETTE;
}
