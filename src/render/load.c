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
	return written < (int)sizeof error->path ? OT_OK : OT_ERR_ARGS;
}

static bool draws_layer(const ren_manifest *manifest, int32_t variant, int32_t layer)
{
	for (int32_t s = 0; s < manifest->sheet_count; s++) {
		if (manifest->sheet[s].variant == variant && manifest->sheet[s].layer == layer) {
			return true;
		}
	}
	return false;
}

static bool has_mount(const ren_grid *grid, core_str name)
{
	for (int32_t i = 0; i < grid->point_count; i++) {
		if (grid->point[i].kind == REN_POINT_MOUNT && core_str_same(grid->point[i].name, name)) {
			return true;
		}
	}
	return false;
}

static OT_MUST_USE ot_err check_grid(const ren_item *item, int32_t s)
{
	const ren_manifest *manifest = &item->manifest;
	const ren_sheet_key key = manifest->sheet[s];
	const ren_grid *grid = &item->sheet[s].grid;
	if (grid->frames != manifest->animation[key.animation].frames) {
		return OT_ERR_SHEET_FRAMES;
	}
	if (grid->directions != item->sheet[0].grid.directions) {
		return OT_ERR_SHEET_DIRECTIONS;
	}
	for (int32_t child = 0; child < manifest->layer_count; child++) {
		const ren_layer *layer = &manifest->layer[child];
		if (layer->parent == key.layer && draws_layer(manifest, key.variant, child) && !has_mount(grid, layer->mount)) {
			return OT_ERR_SHEET_MOUNT;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_grid(ren_item *item, int32_t s, const char *stem, ren_load_error *error)
{
	ren_sheet *sheet = &item->sheet[s];
	int32_t len = 0;
	ot_err err = sheet_path(&item->manifest, s, stem, ".sheet", error);
	err = err == OT_OK ? read_text(error->path, &sheet->text, &len) : err;
	err = err == OT_OK ? ren_grid_parse(sheet->text, len, &sheet->grid, &error->line) : err;
	if (err != OT_OK) {
		return err;
	}
	error->line = 0;
	return check_grid(item, s);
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
	const ot_err err = ren_png_check(png, size, plte_colors);
	*surface = err == OT_OK ? SDL_LoadPNG_IO(SDL_IOFromConstMem(png, size), true) : NULL;
	SDL_free(png);
	if (err != OT_OK) {
		return err;
	}
	return *surface == NULL ? OT_ERR_SHEET_PNG_FORMAT : OT_OK;
}

static OT_MUST_USE ot_err paint_factions(SDL_Renderer *renderer, const core_palette *palette, ren_sheet *sheet)
{
	SDL_Palette *colors = SDL_GetSurfacePalette(sheet->surface);
	const int32_t first = CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * palette->faction_ramp);
	for (int32_t f = 0; f < palette->faction_count; f++) {
		SDL_Color shades[CORE_PALETTE_SHADES];
		for (int32_t s = 0; s < CORE_PALETTE_SHADES; s++) {
			shades[s] = sdl_color(palette->faction_shade[f][s], first + s);
		}
		if (!SDL_SetPaletteColors(colors, shades, first, CORE_PALETTE_SHADES)) {
			return OT_ERR_PLATFORM;
		}
		sheet->texture[f] = SDL_CreateTextureFromSurface(renderer, sheet->surface);
		if (sheet->texture[f] == NULL || !SDL_SetTextureScaleMode(sheet->texture[f], SDL_SCALEMODE_NEAREST)) {
			return OT_ERR_PLATFORM;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_image(SDL_Renderer *renderer, const core_palette *palette, ren_item *item, int32_t s,
	const char *stem, ren_load_error *error)
{
	ren_sheet *sheet = &item->sheet[s];
	int32_t plte_colors = 0;
	ot_err err = sheet_path(&item->manifest, s, stem, ".png", error);
	err = err == OT_OK ? read_image(error->path, &sheet->surface, &plte_colors) : err;
	err = err == OT_OK ? check_image(sheet->surface, &sheet->grid, palette, plte_colors) : err;
	return err == OT_OK ? paint_factions(renderer, palette, sheet) : err;
}

static OT_MUST_USE ot_err load_files(SDL_Renderer *renderer, const core_palette *palette, const char *dir,
	const char *name, ren_item *item, ren_load_error *error)
{
	char stem[REN_MAX_PATH];
	const int stem_len = SDL_snprintf(stem, sizeof stem, "%s/%s", dir, name);
	const int item_len = SDL_snprintf(error->path, sizeof error->path, "%s.item", stem);
	if (stem_len >= (int)sizeof stem || item_len >= (int)sizeof error->path) {
		return OT_ERR_ARGS;
	}
	int32_t len = 0;
	ot_err err = read_text(error->path, &item->text, &len);
	err = err == OT_OK ? ren_manifest_parse(item->text, len, &item->manifest, &error->line) : err;
	for (int32_t s = 0; err == OT_OK && s < item->manifest.sheet_count; s++) {
		err = load_grid(item, s, stem, error);
	}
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
