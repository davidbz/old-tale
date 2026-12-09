#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "core/tbl.h"
#include "spritetracer/tracer.h"

enum {
	ARG_PALETTE = 1,
	ARG_OUT_DIR,
	ARG_NAME,
	ARG_FIRST_MODEL,
};

enum {
	EXIT_USAGE = 2,
	PATH_CAPACITY = 4096,
	REASON_CAPACITY = 512,
};

enum {
	OUTPUT_COLOR,
	OUTPUT_SHADOW,
	OUTPUT_SHEET,
	OUTPUTS,
};

static const char *const k_suffixes[OUTPUTS] = {
	[OUTPUT_COLOR] = ".png",
	[OUTPUT_SHADOW] = ".shadow.png",
	[OUTPUT_SHEET] = ".sheet",
};
static const char k_part_suffix[] = ".part";

typedef struct path {
	char text[PATH_CAPACITY];
} path;

/* The command line, with every output's final path and the path it is
 * written to before it moves there. */
typedef struct request {
	const char *palette;
	const char *name;
	int32_t frame_count;
	const char *const *models;
	path final[OUTPUTS];
	path part[OUTPUTS];
} request;

/* What main reports: the file or sheet at fault, its line when above 0, why,
 * and a file that the cleanup after the error could not remove. */
typedef struct failure {
	const char *subject;
	int32_t line;
	char reason[REASON_CAPACITY];
	const char *left_behind;
} failure;

/* Model and palette names are views into their files' text, so the text
 * lives as long as the job. */
typedef struct job {
	void *palette_text;
	core_palette palette;
	void *model_text[TRACER_MAX_FRAMES];
	tracer_model frames[TRACER_MAX_FRAMES];
	tracer_ramps ramps[TRACER_MAX_FRAMES];
	tracer_sheet sheet;
	uint8_t *color;
	uint8_t *shadow;
} job;

static bool name_path(path *out, const char *out_dir, const char *name, const char *suffix, const char *part)
{
	const int written = snprintf(out->text, sizeof out->text, "%s/%s%s%s", out_dir, name, suffix, part);
	return (bool)(written > 0 && (size_t)written < sizeof out->text);
}

/* Names joined by dots, such as ITEM.VARIANT.LAYER.ANIMATION (docs/asset-formats.md). */
static bool is_sheet_name(const char *name)
{
	core_str rest = { .ptr = name, .len = (int32_t)strlen(name) };
	for (;;) {
		const int32_t dot = core_str_find(rest, '.');
		const int32_t end = dot < 0 ? rest.len : dot;
		if (core_tbl_check_name(core_str_slice(rest, 0, end)) != OT_OK) {
			return false;
		}
		if (dot < 0) {
			return true;
		}
		rest = core_str_slice(rest, dot + 1, rest.len);
	}
}

static OT_MUST_USE ot_err parse_request(int argc, const char *const *argv, request *out)
{
	if (argc <= ARG_FIRST_MODEL || argc - ARG_FIRST_MODEL > TRACER_MAX_FRAMES) {
		return OT_ERR_ARGS;
	}
	const char *out_dir = argv[ARG_OUT_DIR];
	const char *name = argv[ARG_NAME];
	if (out_dir[0] == '\0') {
		return OT_ERR_ARGS;
	}
	out->palette = argv[ARG_PALETTE];
	out->name = name;
	out->frame_count = argc - ARG_FIRST_MODEL;
	out->models = argv + ARG_FIRST_MODEL;
	for (int32_t i = 0; i < OUTPUTS; i++) {
		if (!name_path(&out->final[i], out_dir, name, k_suffixes[i], "") ||
			!name_path(&out->part[i], out_dir, name, k_suffixes[i], k_part_suffix)) {
			return OT_ERR_ARGS;
		}
	}
	return is_sheet_name(name) ? OT_OK : OT_ERR_ARGS;
}

static void blame_sdl(failure *why, const char *subject)
{
	why->subject = subject;
	(void)snprintf(why->reason, sizeof why->reason, "%s", SDL_GetError());
}

static OT_MUST_USE ot_err read_file(const char *file, void **text, int32_t *len, failure *why)
{
	size_t size = 0;
	*text = SDL_LoadFile(file, &size);
	if (*text == NULL) {
		blame_sdl(why, file);
		return OT_ERR_FILE_READ;
	}
	why->subject = file;
	if (size > INT32_MAX) {
		(void)snprintf(why->reason, sizeof why->reason, "larger than %d bytes", INT32_MAX);
		return OT_ERR_FILE_READ;
	}
	*len = (int32_t)size;
	return OT_OK;
}

static OT_MUST_USE ot_err load_palette(const request *req, job *j, failure *why)
{
	int32_t len = 0;
	const ot_err err = read_file(req->palette, &j->palette_text, &len, why);
	if (err != OT_OK) {
		return err;
	}
	return core_palette_load(j->palette_text, len, &j->palette, &why->line);
}

static OT_MUST_USE ot_err init_ramps(const request *req, job *j, int32_t f, failure *why)
{
	core_str unknown_ramp = { .len = 0 };
	const ot_err err = tracer_ramps_init(&j->frames[f], &j->palette, &j->ramps[f], &unknown_ramp);
	if (err == OT_OK) {
		return OT_OK;
	}
	why->subject = err == OT_ERR_PALETTE_NO_WEATHERING_RAMP ? req->palette : req->models[f];
	(void)snprintf(why->reason, sizeof why->reason, "ramp %.*s", (int)unknown_ramp.len, unknown_ramp.ptr);
	return err;
}

static OT_MUST_USE ot_err load_frame(const request *req, job *j, int32_t f, failure *why)
{
	int32_t len = 0;
	const ot_err err = read_file(req->models[f], &j->model_text[f], &len, why);
	if (err != OT_OK) {
		return err;
	}
	const ot_err load_err = tracer_model_load(j->model_text[f], len, &j->frames[f], &why->line);
	if (load_err != OT_OK) {
		return load_err;
	}
	return init_ramps(req, j, f, why);
}

static OT_MUST_USE ot_err lay_out(const request *req, job *j, failure *why)
{
	int32_t bad_frame = 0;
	const ot_err err = tracer_sheet_layout(j->frames, req->frame_count, &j->sheet, &bad_frame);
	why->subject = req->name;
	if (err == OT_ERR_SHEET_TOO_LARGE) {
		(void)snprintf(why->reason, sizeof why->reason, "a cell would pass %d px on a side", TRACER_MAX_CELL_SIDE);
	}
	if (err == OT_ERR_SHEET_GROUND || err == OT_ERR_SHEET_DIRECTIONS || err == OT_ERR_SHEET_POINTS) {
		why->subject = req->models[bad_frame];
		(void)snprintf(why->reason, sizeof why->reason, "differs from %s", req->models[0]);
	}
	return err;
}

static OT_MUST_USE ot_err render(job *j)
{
	const tracer_sheet *sheet = &j->sheet;
	const size_t pixels =
		(size_t)sheet->directions * (size_t)sheet->cell_width * (size_t)sheet->frame_count * (size_t)sheet->cell_height;
	j->color = malloc(pixels);
	j->shadow = malloc(pixels);
	if (j->color == NULL || j->shadow == NULL) {
		return OT_ERR_NO_MEMORY;
	}
	tracer_sheet_render(sheet, j->frames, j->ramps, j->color, j->shadow);
	return OT_OK;
}

static OT_MUST_USE ot_err save_part(const request *req, const job *j, int32_t output)
{
	const char *part = req->part[output].text;
	if (output == OUTPUT_SHEET) {
		return tracer_sheet_save(part, &j->sheet, &j->frames[0]);
	}
	const int32_t width = j->sheet.directions * j->sheet.cell_width;
	const int32_t height = j->sheet.frame_count * j->sheet.cell_height;
	const uint8_t *pixels = output == OUTPUT_COLOR ? j->color : j->shadow;
	return tracer_png_save(part, &j->palette, width, height, pixels);
}

static OT_MUST_USE ot_err save_parts(const request *req, const job *j, failure *why)
{
	for (int32_t output = 0; output < OUTPUTS; output++) {
		const ot_err err = save_part(req, j, output);
		if (err != OT_OK) {
			blame_sdl(why, req->part[output].text);
			return err;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err publish(const request *req, int32_t *published, failure *why)
{
	for (int32_t output = 0; output < OUTPUTS; output++) {
		if (!SDL_RenamePath(req->part[output].text, req->final[output].text)) {
			blame_sdl(why, req->final[output].text);
			return OT_ERR_FILE_RENAME;
		}
		*published = output + 1;
	}
	return OT_OK;
}

/* A folder in the way of an output isn't the tracer's to remove. */
static void remove_files(const path *files, int32_t first, int32_t end, failure *why)
{
	for (int32_t i = first; i < end; i++) {
		SDL_PathInfo info;
		if (!SDL_GetPathInfo(files[i].text, &info) || info.type != SDL_PATHTYPE_FILE) {
			continue;
		}
		if (!SDL_RemovePath(files[i].text)) {
			why->left_behind = files[i].text;
		}
	}
}

/* Every output is written to its part path and moved into place only after
 * all three are written, so an error leaves none of this run's files. A
 * failed move also removes the sheet's outputs from an earlier run, so
 * OUTDIR never holds a mixed set. */
static OT_MUST_USE ot_err write_outputs(const request *req, const job *j, failure *why)
{
	ot_err err = save_parts(req, j, why);
	if (err != OT_OK) {
		remove_files(req->part, 0, OUTPUTS, why);
		return err;
	}
	int32_t published = 0;
	err = publish(req, &published, why);
	if (err != OT_OK) {
		remove_files(req->final, 0, OUTPUTS, why);
		remove_files(req->part, published, OUTPUTS, why);
	}
	return err;
}

static OT_MUST_USE ot_err run(const request *req, job *j, failure *why)
{
	ot_err err = load_palette(req, j, why);
	for (int32_t f = 0; err == OT_OK && f < req->frame_count; f++) {
		err = load_frame(req, j, f, why);
	}
	if (err != OT_OK) {
		return err;
	}
	err = lay_out(req, j, why);
	if (err != OT_OK) {
		return err;
	}
	err = render(j);
	if (err != OT_OK) {
		return err;
	}
	return write_outputs(req, j, why);
}

static void release(job *j)
{
	SDL_free(j->palette_text);
	for (int32_t f = 0; f < TRACER_MAX_FRAMES; f++) {
		SDL_free(j->model_text[f]);
	}
	free(j->color);
	free(j->shadow);
	free(j);
}

static void report(ot_err err, const failure *why)
{
	(void)fprintf(stderr, "old-tale-spritetracer: %s: %s", ot_err_str(err), why->subject);
	if (why->line > 0) {
		(void)fprintf(stderr, ":%d", (int)why->line);
	}
	if (why->reason[0] != '\0') {
		(void)fprintf(stderr, ": %s", why->reason);
	}
	if (why->left_behind != NULL) {
		(void)fprintf(stderr, " (could not remove %s)", why->left_behind);
	}
	(void)fputc('\n', stderr);
}

int main(int argc, char **argv)
{
	request req;
	if (parse_request(argc, (const char *const *)argv, &req) != OT_OK) {
		(void)fprintf(stderr,
			"old-tale-spritetracer: %s\nusage: old-tale-spritetracer PALETTE OUTDIR NAME MODEL...\n"
			"NAME is names joined by dots, and the models are 1 to %d frames in order\n",
			ot_err_str(OT_ERR_ARGS), TRACER_MAX_FRAMES);
		return EXIT_USAGE;
	}
	job *j = calloc(1, sizeof *j);
	if (j == NULL) {
		(void)fprintf(stderr, "old-tale-spritetracer: %s: %s\n", ot_err_str(OT_ERR_NO_MEMORY), req.name);
		return EXIT_FAILURE;
	}
	failure why = { .subject = req.name };
	const ot_err err = run(&req, j, &why);
	if (err != OT_OK) {
		report(err, &why);
	}
	release(j);
	return err == OT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
