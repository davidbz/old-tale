#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

enum {
	WIDTH = 13,
	HEIGHT = 5,
	PIXELS = WIDTH * HEIGHT,
	UNTOUCHED_LINE = -7,
	MAX_CHUNKS = 16,
	LENGTH_SIZE = 4,
	TYPE_SIZE = 4,
	CRC_SIZE = 4,
	CHUNK_OVERHEAD = LENGTH_SIZE + TYPE_SIZE + CRC_SIZE,
	IHDR_SIZE = 13,
	IHDR_HEIGHT_AT = 4,
	IHDR_DEPTH_AT = 8,
	BIT_DEPTH = 8,
	INDEXED = 3,
	DEFLATE = 0,
	ADAPTIVE_FILTERS = 0,
	NOT_INTERLACED = 0,
	PLTE_ENTRY_SIZE = 3,
	BITS_PER_BYTE = 8,
	RED = 0,
	GREEN = 1,
	BLUE = 2,
};

static const uint32_t k_byte_shift = 8U;

static const uint32_t k_crc_seed = 0xffffffffU;
static const uint32_t k_crc_polynomial = 0xedb88320U;
static const uint8_t k_signature[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
static const uint8_t k_header_after_size[] = { BIT_DEPTH, INDEXED, DEFLATE, ADAPTIVE_FILTERS, NOT_INTERLACED };
static const char k_saved[] = OT_OUT_DIR "/test_tracer_png.png";
static const char k_unwritable[] = OT_OUT_DIR "/no_such_folder/test_tracer_png.png";

typedef struct png_chunk {
	const uint8_t *type;
	const uint8_t *data;
	uint32_t length;
} png_chunk;

typedef struct png_chunks {
	int32_t count;
	png_chunk chunk[MAX_CHUNKS];
} png_chunks;

typedef struct chunk_rule {
	const char *type;
	int32_t least;
	int32_t most;
} chunk_rule;

static const chunk_rule k_chunk_rules[] = {
	{ "IHDR", 1, 1 },
	{ "PLTE", 1, 1 },
	{ "tRNS", 1, 1 },
	{ "IDAT", 1, MAX_CHUNKS },
	{ "IEND", 1, 1 },
};

static int load_master(core_palette *palette, void **text)
{
	size_t size = 0;
	*text = SDL_LoadFile(OT_PALETTE_PATH, &size);
	OT_EXPECT(*text != NULL);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(core_palette_load(*text, (int32_t)size, palette, &line), OT_OK);
	return 0;
}

static void fill(uint8_t *pixels, int32_t colors)
{
	for (int32_t i = 0; i < PIXELS; i++) {
		pixels[i] = (uint8_t)(i % colors);
	}
}

static uint32_t read_big_endian(const uint8_t *bytes, int32_t count)
{
	uint32_t value = 0;
	for (int32_t i = 0; i < count; i++) {
		value = (value << k_byte_shift) | bytes[i];
	}
	return value;
}

static uint32_t read_u32(const uint8_t *bytes)
{
	return read_big_endian(bytes, LENGTH_SIZE);
}

static uint32_t rgb_of(uint8_t r, uint8_t g, uint8_t b)
{
	const uint8_t bytes[] = { r, g, b };
	return read_big_endian(bytes, PLTE_ENTRY_SIZE);
}

static uint32_t crc32(const uint8_t *bytes, size_t size)
{
	uint32_t crc = k_crc_seed;
	for (size_t i = 0; i < size; i++) {
		crc ^= bytes[i];
		for (int32_t bit = 0; bit < BITS_PER_BYTE; bit++) {
			crc = (crc >> 1U) ^ (k_crc_polynomial & (0U - (crc & 1U)));
		}
	}
	return ~crc;
}

static int read_chunk(const uint8_t *bytes, size_t left, png_chunk *out)
{
	OT_EXPECT(left >= CHUNK_OVERHEAD);
	const uint32_t length = read_u32(bytes);
	OT_EXPECT(length <= left - CHUNK_OVERHEAD);
	const uint8_t *type = bytes + LENGTH_SIZE;
	OT_EXPECT(crc32(type, TYPE_SIZE + (size_t)length) == read_u32(type + TYPE_SIZE + length));
	*out = (png_chunk){ .type = type, .data = type + TYPE_SIZE, .length = length };
	return 0;
}

static int read_chunks(const uint8_t *bytes, size_t size, png_chunks *out)
{
	OT_EXPECT(size >= sizeof(k_signature) && memcmp(bytes, k_signature, sizeof(k_signature)) == 0);
	out->count = 0;
	for (size_t at = sizeof(k_signature); at < size;) {
		OT_EXPECT(out->count < MAX_CHUNKS);
		png_chunk *chunk = &out->chunk[out->count];
		OT_EXPECT_EQ_I64(read_chunk(bytes + at, size - at, chunk), 0);
		out->count++;
		at += CHUNK_OVERHEAD + (size_t)chunk->length;
	}
	return 0;
}

static bool is_type(const png_chunk *chunk, const char *type)
{
	return (bool)(memcmp(chunk->type, type, TYPE_SIZE) == 0);
}

static const png_chunk *find(const png_chunks *png, const char *type, int32_t *count)
{
	const png_chunk *found = NULL;
	*count = 0;
	for (int32_t i = 0; i < png->count; i++) {
		if (is_type(&png->chunk[i], type)) {
			found = found == NULL ? &png->chunk[i] : found;
			(*count)++;
		}
	}
	return found;
}

static int check_chunk_counts(const png_chunks *png)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_chunk_rules); i++) {
		int32_t count = 0;
		(void)find(png, k_chunk_rules[i].type, &count);
		OT_EXPECT(count >= k_chunk_rules[i].least && count <= k_chunk_rules[i].most);
	}
	return 0;
}

static bool is_listed(const png_chunk *chunk)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_chunk_rules); i++) {
		if (is_type(chunk, k_chunk_rules[i].type)) {
			return true;
		}
	}
	return false;
}

static int check_chunk_list(const png_chunks *png)
{
	OT_EXPECT(png->count > 0 && is_type(&png->chunk[0], "IHDR") && is_type(&png->chunk[png->count - 1], "IEND"));
	for (int32_t i = 0; i < png->count; i++) {
		OT_EXPECT(is_listed(&png->chunk[i]));
	}
	return check_chunk_counts(png);
}

static int check_header(const png_chunks *png)
{
	int32_t count = 0;
	const png_chunk *ihdr = find(png, "IHDR", &count);
	OT_EXPECT(ihdr != NULL && ihdr->length == IHDR_SIZE);
	OT_EXPECT_EQ_I64(read_u32(ihdr->data), WIDTH);
	OT_EXPECT_EQ_I64(read_u32(ihdr->data + IHDR_HEIGHT_AT), HEIGHT);
	OT_EXPECT(memcmp(ihdr->data + IHDR_DEPTH_AT, k_header_after_size, sizeof(k_header_after_size)) == 0);
	return 0;
}

static int check_plte(const png_chunks *png, const core_palette *palette)
{
	int32_t count = 0;
	const png_chunk *plte = find(png, "PLTE", &count);
	OT_EXPECT(plte != NULL);
	OT_EXPECT_EQ_I64(plte->length, (int64_t)palette->color_count * PLTE_ENTRY_SIZE);
	for (int32_t i = 0; i < palette->color_count; i++) {
		const uint8_t *entry = plte->data + ((ptrdiff_t)i * PLTE_ENTRY_SIZE);
		OT_EXPECT_EQ_I64(rgb_of(entry[RED], entry[GREEN], entry[BLUE]), palette->color[i]);
	}
	return 0;
}

static int check_trns(const png_chunks *png, const core_palette *palette)
{
	int32_t count = 0;
	const png_chunk *trns = find(png, "tRNS", &count);
	OT_EXPECT(trns != NULL && trns->length >= 1 && trns->length <= (uint32_t)palette->color_count);
	for (uint32_t i = 0; i < trns->length; i++) {
		OT_EXPECT_EQ_I64(trns->data[i], i == CORE_PALETTE_TRANSPARENT ? SDL_ALPHA_TRANSPARENT : SDL_ALPHA_OPAQUE);
	}
	return 0;
}

static int check_chunks(const uint8_t *bytes, size_t size, const core_palette *palette)
{
	png_chunks png;
	OT_EXPECT_EQ_I64(read_chunks(bytes, size, &png), 0);
	OT_EXPECT_EQ_I64(check_chunk_list(&png), 0);
	OT_EXPECT_EQ_I64(check_header(&png), 0);
	OT_EXPECT_EQ_I64(check_plte(&png, palette), 0);
	OT_EXPECT_EQ_I64(check_trns(&png, palette), 0);
	return 0;
}

static int check_file(const core_palette *palette)
{
	size_t size = 0;
	uint8_t *bytes = SDL_LoadFile(k_saved, &size);
	OT_EXPECT(bytes != NULL);
	const int result = check_chunks(bytes, size, palette);
	SDL_free(bytes);
	return result;
}

static bool is_master_color(SDL_Color color, const core_palette *palette, int32_t i)
{
	const uint8_t alpha = i == CORE_PALETTE_TRANSPARENT ? SDL_ALPHA_TRANSPARENT : SDL_ALPHA_OPAQUE;
	return (bool)(rgb_of(color.r, color.g, color.b) == palette->color[i] && color.a == alpha);
}

static int check_palette(const SDL_Palette *loaded, const core_palette *palette)
{
	OT_EXPECT(loaded != NULL && loaded->ncolors >= palette->color_count);
	for (int32_t i = 0; i < palette->color_count; i++) {
		OT_EXPECT(is_master_color(loaded->colors[i], palette, i));
	}
	return 0;
}

static bool has_pixels(const SDL_Surface *loaded, const uint8_t *pixels)
{
	const uint8_t *rows = loaded->pixels;
	for (int32_t y = 0; y < HEIGHT; y++) {
		if (memcmp(rows + ((ptrdiff_t)y * loaded->pitch), pixels + ((ptrdiff_t)y * WIDTH), WIDTH) != 0) {
			return false;
		}
	}
	return true;
}

static int check_surface(SDL_Surface *loaded, const core_palette *palette, const uint8_t *pixels)
{
	OT_EXPECT_EQ_I64(loaded->format, SDL_PIXELFORMAT_INDEX8);
	OT_EXPECT(loaded->w == WIDTH && loaded->h == HEIGHT);
	OT_EXPECT_EQ_I64(check_palette(SDL_GetSurfacePalette(loaded), palette), 0);
	OT_EXPECT(has_pixels(loaded, pixels));
	return 0;
}

static int check_loaded(const core_palette *palette, const uint8_t *pixels)
{
	SDL_Surface *loaded = SDL_LoadPNG(k_saved);
	OT_EXPECT(loaded != NULL);
	const int result = check_surface(loaded, palette, pixels);
	SDL_DestroySurface(loaded);
	return result;
}

static int test_writes_the_chunks_the_gallery_reads(void)
{
	core_palette palette;
	void *text = NULL;
	OT_EXPECT_EQ_I64(load_master(&palette, &text), 0);
	uint8_t pixels[PIXELS];
	fill(pixels, palette.color_count);
	OT_EXPECT_EQ_I64(tracer_png_save(k_saved, &palette, WIDTH, HEIGHT, pixels), OT_OK);
	const int result = check_file(&palette);
	SDL_free(text);
	return result;
}

static int test_sdl_loads_what_it_saved(void)
{
	core_palette palette;
	void *text = NULL;
	OT_EXPECT_EQ_I64(load_master(&palette, &text), 0);
	uint8_t pixels[PIXELS];
	fill(pixels, palette.color_count);
	OT_EXPECT_EQ_I64(tracer_png_save(k_saved, &palette, WIDTH, HEIGHT, pixels), OT_OK);
	const int result = check_loaded(&palette, pixels);
	SDL_free(text);
	return result;
}

static int test_fails_on_a_path_it_cannot_write(void)
{
	core_palette palette;
	void *text = NULL;
	OT_EXPECT_EQ_I64(load_master(&palette, &text), 0);
	uint8_t pixels[PIXELS];
	fill(pixels, palette.color_count);
	const ot_err err = tracer_png_save(k_unwritable, &palette, WIDTH, HEIGHT, pixels);
	SDL_free(text);
	OT_EXPECT_EQ_I64(err, OT_ERR_PNG_SAVE);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_writes_the_chunks_the_gallery_reads),
	OT_TEST_CASE(test_sdl_loads_what_it_saved),
	OT_TEST_CASE(test_fails_on_a_path_it_cannot_write),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
