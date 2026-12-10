/* Fuzz xboot's base64 codec (src/lib/libc/crypto/base64.c): encode/decode round-trip of the raw
 * input, plus a decode of the input itself, sizing buffers with the library's own
 * base64_encode_size()/base64_decode_size(). */
#include <types.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <malloc.h>
#include <base64.h>

/* base64_encode() takes any bytes: encode the whole input, then decode the encoding again and
 * check it round-trips (a mismatch is a real encoder/decoder bug, so trap). */
static void roundtrip(const char * data, int len)
{
	char * enc = malloc(base64_encode_size(len) + 1);
	char * dec = malloc(base64_decode_size(base64_encode_size(len)) + 1);
	int e, d;

	if(enc && dec)
	{
		e = base64_encode(data, len, enc);
		if(e > base64_encode_size(len) || (e % 4) != 0)
			__builtin_trap();
		d = base64_decode(enc, e, dec);
		if(d != len || memcmp(dec, data, len) != 0)
			__builtin_trap();
	}
	free(enc);
	free(dec);
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	int len = (int)(size > 65536 ? 65536 : size);
	char * in;
	char * out;
	int n;

	roundtrip((const char *)data, len);
	/* Contract: base64_decode() sizes nothing itself; the output must hold base64_decode_size(len),
	 * which only covers whole 4-char groups. Its in-tree caller (src/framework/codec/l-base64.c)
	 * rejects any length that is not a multiple of 4 before decoding, so do the same for the
	 * decode of the raw input (the encode round-trip above already ran on it). */
	if(len % 4 != 0)
		return 0;
	in = malloc(len + 1);
	out = malloc(base64_decode_size(len) + 1);
	if(in && out)
	{
		memcpy(in, data, len);
		in[len] = 0;
		n = base64_decode(in, len, out);
		if(n > 0 && n <= base64_decode_size(len))
			roundtrip(out, n);
	}
	free(in);
	free(out);
	return 0;
}
