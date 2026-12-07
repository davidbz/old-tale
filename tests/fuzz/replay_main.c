/*
 * replay_main.c: runs a fuzz target once on each file named on the command
 * line. Every build links it with each fuzz target, so ctest replays the
 * committed corpus on every OS, and a crash that was found and saved there
 * stays a regression test. The fuzz preset links libFuzzer's own main instead.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

enum {
	/* Corpus files are small; a larger one is a mistake in the corpus. */
	MAX_INPUT = 1 << 20,
};

static int replay(const char *path)
{
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		(void)fprintf(stderr, "%s: cannot open\n", path);
		return 1;
	}
	uint8_t *data = malloc(MAX_INPUT);
	if (data == NULL) {
		(void)fclose(file);
		return 1;
	}
	const size_t size = fread(data, 1, MAX_INPUT, file);
	const int read_failed = ferror(file) != 0 || (size == MAX_INPUT && fgetc(file) != EOF);
	(void)fclose(file);
	if (read_failed) {
		(void)fprintf(stderr, "%s: cannot read, or larger than %d bytes\n", path, MAX_INPUT);
		free(data);
		return 1;
	}
	(void)LLVMFuzzerTestOneInput(data, size);
	free(data);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		(void)fprintf(stderr, "usage: %s <input>...\n", argv[0]);
		return 2;
	}
	for (int i = 1; i < argc; i++) {
		if (replay(argv[i]) != 0) {
			return 1;
		}
		(void)printf("replayed %s\n", argv[i]);
	}
	return 0;
}
