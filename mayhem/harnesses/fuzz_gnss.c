/* Fuzz xboot's GNSS NMEA-0183 reader (src/driver/gnss/gnss.c) through its public entry point
 * gnss_refresh(): a gnss_t whose read() callback (what a UART-backed driver provides) serves the
 * fuzz input in 256-byte reads, exactly as the receiver's byte stream would arrive. gnss_refresh()
 * tokenizes the sentences, checks the checksum and runs the GGA/RMC/VTG/GSA/GSV parsers.
 * The gnss_t (and its NMEA tokenizer state) is zeroed for every input. */
#include <xboot.h>
#include <gnss/gnss.h>

static const uint8_t * in_data;
static size_t in_size, in_pos;

static int fuzz_gnss_read(struct gnss_t * nav, void * buf, int count)
{
	size_t n = in_size - in_pos;
	if(n > (size_t)count)
		n = count;
	memcpy(buf, in_data + in_pos, n);
	in_pos += n;
	return (int)n;
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static struct gnss_t nav;

	memset(&nav, 0, sizeof(nav));
	nav.name = "gnss-fuzz";
	nav.read = fuzz_gnss_read;
	in_data = data;
	in_size = size;
	in_pos = 0;
	gnss_refresh(&nav);
	return 0;
}
