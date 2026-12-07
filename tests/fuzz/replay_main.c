#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "fuzz_target.h"

enum {
	MAX_INPUT_BYTES = 1024 * 1024,
	MIN_ARGC = 2,
	EXIT_USAGE = 2,
};

/* The Windows C runtime deprecates fopen; other C libraries lack fopen_s. */
static FILE *open_binary(const char *path)
{
#ifdef _WIN32
	FILE *file = NULL;
	return fopen_s(&file, path, "rb") == 0 ? file : NULL;
#else
	return fopen(path, "rb");
#endif
}

static int replay(const char *path)
{
	FILE *file = open_binary(path);
	if (file == NULL) {
		(void)fprintf(stderr, "%s: cannot open\n", path);
		return 1;
	}
	uint8_t *data = malloc(MAX_INPUT_BYTES);
	if (data == NULL) {
		(void)fclose(file);
		return 1;
	}
	const size_t size = fread(data, 1, MAX_INPUT_BYTES, file);
	const int read_failed = ferror(file) != 0 || (size == MAX_INPUT_BYTES && fgetc(file) != EOF);
	(void)fclose(file);
	if (read_failed) {
		(void)fprintf(stderr, "%s: cannot read, or larger than %d bytes\n", path, MAX_INPUT_BYTES);
		free(data);
		return 1;
	}
	(void)LLVMFuzzerTestOneInput(data, size);
	free(data);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < MIN_ARGC) {
		(void)fprintf(stderr, "usage: %s <input>...\n", argv[0]);
		return EXIT_USAGE;
	}
	for (int i = 1; i < argc; i++) {
		if (replay(argv[i]) != 0) {
			return EXIT_FAILURE;
		}
		(void)printf("replayed %s\n", argv[i]);
	}
	return EXIT_SUCCESS;
}
