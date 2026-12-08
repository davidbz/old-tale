#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_surface.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "spritetracer/tracer.h"

static const uint32_t k_red_shift = 16U;
static const uint32_t k_green_shift = 8U;

static SDL_Color sdl_color(const core_palette *palette, int32_t index)
{
	const uint32_t rgb = palette->color[index];
	return (SDL_Color){
		.r = (uint8_t)(rgb >> k_red_shift),
		.g = (uint8_t)(rgb >> k_green_shift),
		.b = (uint8_t)rgb,
		.a = index == CORE_PALETTE_TRANSPARENT ? SDL_ALPHA_TRANSPARENT : SDL_ALPHA_OPAQUE,
	};
}

static OT_MUST_USE ot_err set_palette(SDL_Surface *surface, const core_palette *palette)
{
	SDL_Color colors[CORE_PALETTE_MAX_COLORS];
	for (int32_t i = 0; i < palette->color_count; i++) {
		colors[i] = sdl_color(palette, i);
	}
	SDL_Palette *sdl_palette = SDL_CreatePalette(palette->color_count);
	if (sdl_palette == NULL) {
		return OT_ERR_PNG_SAVE;
	}
	const bool set = (bool)(SDL_SetPaletteColors(sdl_palette, colors, 0, palette->color_count) &&
		SDL_SetSurfacePalette(surface, sdl_palette));
	SDL_DestroyPalette(sdl_palette);
	return set ? OT_OK : OT_ERR_PNG_SAVE;
}

static void copy_indices(const SDL_Surface *surface, const core_palette *palette, const uint8_t *pixels)
{
	uint8_t *rows = surface->pixels;
	for (int32_t y = 0; y < surface->h; y++) {
		for (int32_t x = 0; x < surface->w; x++) {
			const uint8_t index = pixels[(y * surface->w) + x];
			assert(index < palette->color_count);
			rows[(y * surface->pitch) + x] = index;
		}
	}
}

static OT_MUST_USE ot_err save_surface(
	SDL_Surface *surface, const char *path, const core_palette *palette, const uint8_t *pixels)
{
	const ot_err err = set_palette(surface, palette);
	if (err != OT_OK) {
		return err;
	}
	copy_indices(surface, palette, pixels);
	if (!SDL_SavePNG(surface, path)) {
		return OT_ERR_PNG_SAVE;
	}
	return OT_OK;
}

ot_err tracer_png_save(
	const char *path, const core_palette *palette, int32_t width, int32_t height, const uint8_t *pixels)
{
	SDL_Surface *surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_INDEX8);
	if (surface == NULL) {
		return OT_ERR_PNG_SAVE;
	}
	const ot_err err = save_surface(surface, path, palette, pixels);
	SDL_DestroySurface(surface);
	return err;
}
