// Runs a libFuzzer target on the files named, for compilers without the libFuzzer runtime.
//
// GPL-2.0-or-later.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; ++i)
	{
		FILE *f = fopen(argv[i],"rb");
		long  size;
		uint8_t *data;

		if (!f || fseek(f,0,SEEK_END) != 0 || (size = ftell(f)) < 0) { perror(argv[i]); return 2; }
		rewind(f);
		data = malloc(size ? size : 1);			// exactly as long as the file: a read past it is found
		if (!data || fread(data,1,size,f) != (size_t) size) { perror(argv[i]); return 2; }
		fclose(f);
		LLVMFuzzerTestOneInput(data,size);
		free(data);
	}
	printf("replayed %d inputs\n",argc - 1);
	return argc > 1 ? 0 : 3;
}
