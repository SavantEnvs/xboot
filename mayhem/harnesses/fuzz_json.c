/* Fuzz xboot's JSON parser (src/lib/libx/json.c) through its public API:
 * json_parse() on an exact-size copy of the input, walk the tree, json_free(). */
#include <types.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <malloc.h>
#include <json.h>

static size_t walk(struct json_value_t * v, int depth)
{
	size_t n = 1;
	unsigned int i;
	if(!v || depth > 1000)
		return 0;
	switch(v->type)
	{
	case JSON_OBJECT:
		for(i = 0; i < v->u.object.length; i++)
			n += v->u.object.values[i].name_length + walk(v->u.object.values[i].value, depth + 1);
		break;
	case JSON_ARRAY:
		for(i = 0; i < v->u.array.length; i++)
			n += walk(v->u.array.values[i], depth + 1);
		break;
	case JSON_STRING:
		n += strlen(v->u.string.ptr);
		break;
	default:
		break;
	}
	return n;
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	char errbuf[512];
	char * buf = malloc(size ? size : 1);
	struct json_value_t * v;
	if(!buf)
		return 0;
	memcpy(buf, data, size);
	v = json_parse(buf, size, errbuf);
	if(v)
	{
		walk(v, 0);
		json_free(v);
	}
	free(buf);
	return 0;
}
