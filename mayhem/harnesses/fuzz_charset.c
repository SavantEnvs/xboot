/* Fuzz xboot's UTF-8 / UCS-4 / UTF-16 converters (src/lib/libc/charset/charset.c),
 * used by text rendering and FAT long names. */
#include <types.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <malloc.h>
#include <charset.h>

static volatile size_t sink;

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	char * s = malloc(size + 1);
	uint32_t * ucs = NULL;
	uint32_t ubuf[64];
	uint16_t wbuf[64];
	char obuf[256];
	const char * end;
	ssize_t n;
	if(!s)
		return 0;
	memcpy(s, data, size);
	s[size] = 0;

	sink += utf8_is_valid(s, size);
	sink += utf8_strlen(s);
	sink += utf8_width(s);
	n = utf8_to_ucs4(ubuf, 64, s, size, &end);
	if(n > 0)
	{
		ucs4_to_utf8(ubuf, n, obuf, sizeof(obuf));
		sink += ucs4_width(ubuf[0]);
	}
	n = utf8_to_utf16(wbuf, 64, s, size, &end);
	if(n >= 0)
		sink += n;
	n = utf8_to_ucs4_alloc(s, &ucs, NULL);
	if(n >= 0 && ucs)
	{
		char * r = ucs4_to_utf8_alloc(ucs, n);
		if(r)
		{
			sink += strlen(r);
			free(r);
		}
	}
	if(ucs)
		free(ucs);
	free(s);
	return 0;
}
