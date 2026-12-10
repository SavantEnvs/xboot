/* Fuzz xboot's URI splitter (src/lib/libx/uri.c): uri_alloc() on a NUL-terminated copy. */
#include <types.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <malloc.h>
#include <uri.h>

static volatile size_t sink;

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	char * s = malloc(size + 1);
	struct uri_t * u;
	if(!s)
		return 0;
	memcpy(s, data, size);
	s[size] = 0;
	u = uri_alloc(s);
	if(u)
	{
		if(u->scheme) sink += strlen(u->scheme);
		if(u->user) sink += strlen(u->user);
		if(u->pass) sink += strlen(u->pass);
		if(u->host) sink += strlen(u->host);
		if(u->path) sink += strlen(u->path);
		if(u->query) sink += strlen(u->query);
		if(u->fragment) sink += strlen(u->fragment);
		sink += u->port;
		uri_free(u);
	}
	free(s);
	return 0;
}
