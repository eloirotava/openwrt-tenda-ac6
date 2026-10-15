/*
 * Roda o LzmaDecode do stub zload (tomada-ecos: zload/LzmaDec.c) no PC,
 * com os mesmos parametros do uncompress(), sobre a carga de um uImage.
 * Compilar: cc -O1 -I<zload> -o t zx-lzmadec-test.c <zload>/LzmaDec.c
 * Uso: t <payload.bin> <offset_do_lzma> <tamanho>
 */
#include <stdio.h>
#include <stdlib.h>
#include "LzmaDec.h"

static void *SzAlloc(void *p, size_t size) { (void)p; return malloc(size); }
static void SzFree(void *p, void *a) { (void)p; free(a); }
static ISzAlloc g_Alloc = { SzAlloc, SzFree };

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	long off = strtol(argv[2], 0, 0), size = strtol(argv[3], 0, 0);
	unsigned char *src = malloc(size), *dst = malloc(16 << 20);
	SizeT dlen = 16 << 20, inSize = size - 13;
	ELzmaStatus status;
	int rc;

	fseek(f, off, SEEK_SET);
	if (fread(src, 1, size, f) != (size_t)size)
		return 2;
	rc = LzmaDecode(dst, &dlen, src + 13, &inSize, src, LZMA_PROPS_SIZE,
			LZMA_FINISH_ANY, &status, &g_Alloc);
	printf("rc=%d status=%d saida=%lu entrada_usada=%lu\n", rc, status,
	       (unsigned long)dlen, (unsigned long)inSize);
	return 0;
}
