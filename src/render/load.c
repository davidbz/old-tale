#include <SDL3/SDL_blendmode.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "render/load.h"
#include "render/sheet.h"

static const uint32_t k_red_shift = 16U;
static const uint32_t k_green_shift = 8U;
static const uint32_t k_channel_mask = 0xffU;

static SDL_Color sdl_color(uint32_t rgb, int32_t index)
{
	return (SDL_Color){
		.r = (uint8_t)((rgb >> k_red_shift) & k_channel_mask),
		.g = (uint8_t)((rgb >> k_green_shift) & k_channel_mask),
		.b = (uint8_t)(rgb & k_channel_mask),
		.a = index == CORE_PALETTE_TRANSPARENT ? SDL_ALPHA_TRANSPARENT : SDL_ALPHA_OPAQUE,
	};
}

static OT_MUST_USE ot_err read_text(const char *path, char **text, int32_t *len)
{
	size_t size = 0;
	*text = SDL_LoadFile(path, &size);
	if (*text == NULL || size > INT32_MAX) {
		return OT_ERR_FILE_READ;
	}
	*len = (int32_t)size;
	return OT_OK;
}

static OT_MUST_USE ot_err sheet_path(
	const ren_manifest *manifest, int32_t s, const char *stem, const char *suffix, ren_load_error *error)
{
	const ren_sheet_key key = manifest->sheet[s];
	const core_str variant = manifest->variant[key.variant];
	const core_str layer = manifest->layer[key.layer].name;
	const core_str animation = manifest->animation[key.animation].name;
	const int written = SDL_snprintf(error->path, sizeof error->path, "%s.%.*s.%.*s.%.*s%s", stem, (int)variant.len,
		variant.ptr, (int)layer.len, layer.ptr, (int)animation.len, animation.ptr, suffix);
	return written < (int)sizeof error->path ? OT_OK : OT_ERR_FILE_READ;
}

static OT_MUST_USE ot_err load_grid(ren_item *item, int32_t s, const char *stem, ren_load_error *error)
{
	ren_sheet *sheet = &item->sheet[s];
	int32_t len = 0;
	ot_err err = sheet_path(&item->manifest, s, stem, ".sheet", error);
	err = err == OT_OK ? read_text(error->path, &sheet->text, &len) : err;
	return err == OT_OK ? ren_grid_parse(sheet->text, len, &item->grid[s], &error->line) : err;
}

static OT_MUST_USE ot_err check_item(const ren_item *item, const char *stem, ren_load_error *error)
{
	int32_t s = 0;
	const ot_err err = ren_item_check(&item->manifest, item->grid, &s);
	if (err == OT_OK) {
		return OT_OK;
	}
	const ot_err path_err = sheet_path(&item->manifest, s, stem, ".sheet", error);
	return path_err == OT_OK ? err : path_err;
}

static bool has_palette(const SDL_Palette *colors, const core_palette *palette)
{
	for (int32_t i = 0; i < palette->color_count; i++) {
		const SDL_Color want = sdl_color(palette->color[i], i);
		const SDL_Color got = colors->colors[i];
		if (got.r != want.r || got.g != want.g || got.b != want.b || got.a != want.a) {
			return false;
		}
	}
	return true;
}

static bool indices_below(const SDL_Surface *surface, int32_t color_count)
{
	const uint8_t *rows = surface->pixels;
	for (int32_t y = 0; y < surface->h; y++) {
		for (int32_t x = 0; x < surface->w; x++) {
			if (rows[((ptrdiff_t)y * surface->pitch) + x] >= color_count) {
				return false;
			}
		}
	}
	return true;
}

static OT_MUST_USE ot_err check_image(
	SDL_Surface *surface, const ren_grid *grid, const core_palette *palette, int32_t plte_colors)
{
	if (surface->format != SDL_PIXELFORMAT_INDEX8) {
		return OT_ERR_SHEET_PNG_FORMAT;
	}
	const SDL_Palette *colors = SDL_GetSurfacePalette(surface);
	if (plte_colors != palette->color_count || colors == NULL || colors->ncolors < plte_colors ||
		!has_palette(colors, palette) || !indices_below(surface, plte_colors)) {
		return OT_ERR_SHEET_PNG_PALETTE;
	}
	if (surface->w != grid->directions * grid->cell[0] || surface->h != grid->frames * grid->cell[1]) {
		return OT_ERR_SHEET_PNG_SIZE;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_image(const char *path, SDL_Surface **surface, int32_t *plte_colors)
{
	size_t size = 0;
	void *png = SDL_LoadFile(path, &size);
	if (png == NULL) {
		return OT_ERR_FILE_READ;
	}
	ot_err err = ren_png_check(png, size, plte_colors);
	SDL_IOStream *stream = err == OT_OK ? SDL_IOFromConstMem(png, size) : NULL;
	err = err == OT_OK && stream == NULL ? OT_ERR_PLATFORM : err;
	*surface = err == OT_OK ? SDL_LoadPNG_IO(stream, true) : NULL;
	err = err == OT_OK && *surface == NULL ? OT_ERR_SHEET_PNG_FORMAT : err;
	SDL_free(png);
	return err;
}

static bool set_ramp(SDL_Palette *colors, int32_t first, const uint32_t *rgb)
{
	SDL_Color shades[CORE_PALETTE_SHADES];
	for (int32_t s = 0; s < CORE_PALETTE_SHADES; s++) {
		shades[s] = sdl_color(rgb[s], first + s);
	}
	return SDL_SetPaletteColors(colors, shades, first, CORE_PALETTE_SHADES);
}

static OT_MUST_USE ot_err paint_factions(SDL_Renderer *renderer, const core_palette *palette, ren_sheet *sheet)
{
	SDL_Palette *colors = SDL_GetSurfacePalette(sheet->surface);
	const int32_t first = CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * palette->faction_ramp);
	for (int32_t f = 0; f < palette->faction_count; f++) {
		if (!set_ramp(colors, first, palette->faction_shade[f])) {
			return OT_ERR_PLATFORM;
		}
		SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, sheet->surface);
		sheet->texture[f] = texture;
		if (texture == NULL || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) ||
			!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND)) {
			return OT_ERR_PLATFORM;
		}
	}
	return set_ramp(colors, first, &palette->color[first]) ? OT_OK : OT_ERR_PLATFORM;
}

static OT_MUST_USE ot_err load_image(SDL_Renderer *renderer, const core_palette *palette, ren_item *item, int32_t s,
	const char *stem, ren_load_error *error)
{
	ren_sheet *sheet = &item->sheet[s];
	int32_t plte_colors = 0;
	ot_err err = sheet_path(&item->manifest, s, stem, ".png", error);
	err = err == OT_OK ? read_image(error->path, &sheet->surface, &plte_colors) : err;
	err = err == OT_OK ? check_image(sheet->surface, &item->grid[s], palette, plte_colors) : err;
	return err == OT_OK ? paint_factions(renderer, palette, sheet) : err;
}

static OT_MUST_USE ot_err load_files(SDL_Renderer *renderer, const core_palette *palette, const char *dir,
	const char *name, ren_item *item, ren_load_error *error)
{
	char stem[REN_MAX_PATH];
	const int stem_len = SDL_snprintf(stem, sizeof stem, "%s/%s", dir, name);
	const int item_len = SDL_snprintf(error->path, sizeof error->path, "%s.item", stem);
	if (stem_len >= (int)sizeof stem || item_len >= (int)sizeof error->path) {
		return OT_ERR_FILE_READ;
	}
	int32_t len = 0;
	ot_err err = read_text(error->path, &item->text, &len);
	err = err == OT_OK ? ren_manifest_parse(item->text, len, &item->manifest, &error->line) : err;
	for (int32_t s = 0; err == OT_OK && s < item->manifest.sheet_count; s++) {
		err = load_grid(item, s, stem, error);
	}
	err = err == OT_OK ? check_item(item, stem, error) : err;
	for (int32_t s = 0; err == OT_OK && s < item->manifest.sheet_count; s++) {
		err = load_image(renderer, palette, item, s, stem, error);
	}
	return err;
}

ot_err ren_item_load(SDL_Renderer *renderer, const core_palette *palette, const char *dir, const char *name,
	ren_item *item, ren_load_error *error)
{
	SDL_zerop(item);
	SDL_zerop(error);
	const ot_err err = load_files(renderer, palette, dir, name, item, error);
	if (err != OT_OK) {
		ren_item_free(item);
	}
	return err;
}

void ren_item_free(ren_item *item)
{
	for (int32_t s = 0; s < REN_MAX_SHEETS; s++) {
		ren_sheet *sheet = &item->sheet[s];
		for (int32_t f = 0; f < CORE_PALETTE_MAX_FACTIONS; f++) {
			if (sheet->texture[f] != NULL) {
				SDL_DestroyTexture(sheet->texture[f]);
			}
		}
		if (sheet->surface != NULL) {
			SDL_DestroySurface(sheet->surface);
		}
		SDL_free(sheet->text);
	}
	SDL_free(item->text);
	SDL_zerop(item);
}
