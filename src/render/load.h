#ifndef REN_LOAD_H
#define REN_LOAD_H

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>

#include <stdint.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "render/sheet.h"

enum {
	REN_MAX_PATH = 512,
};

/* surface keeps the indices, for picking. texture[f] is the sheet repainted in
 * faction f of the palette it was loaded with. */
typedef struct ren_sheet {
	char *text;
	SDL_Surface *surface;
	SDL_Texture *texture[CORE_PALETTE_MAX_FACTIONS];
} ren_sheet;

/* grid[s] and sheet[s] belong to manifest.sheet[s]. Names are views into the
 * texts the item holds. */
typedef struct ren_item {
	char *text;
	ren_manifest manifest;
	ren_grid grid[REN_MAX_SHEETS];
	ren_sheet sheet[REN_MAX_SHEETS];
} ren_item;

/* line is 0 for a fault that isn't on one line of path. */
typedef struct ren_load_error {
	char path[REN_MAX_PATH];
	int32_t line;
} ren_load_error;

/* Loads DIR/NAME.item and the .sheet and .png files of each of its sheets.
 * On failure, item holds nothing and error names the file at fault. */
OT_MUST_USE ot_err ren_item_load(SDL_Renderer *renderer, const core_palette *palette, const char *dir, const char *name,
	ren_item *item, ren_load_error *error);
void ren_item_free(ren_item *item);

#endif
