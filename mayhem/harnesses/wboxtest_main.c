/* Runner for upstream's own whitebox suite (src/wboxtest), the host-runnable groups only:
 * crypto/*, path/*, stdio/sprintf and block/ramdisk (built by mayhem/build.sh). The tests register
 * through wboxtest_initcall (.initcall_8.text), which harnesses/initcalls.ld collects; main() runs
 * the initcalls as xboot's boot does, then wboxtest_run_all(1), which is what upstream's
 * `wboxtest -a` shell command runs. Each assert prints a "[OKAY]" or "[FAIL]" line;
 * mayhem/test.sh counts them.
 *
 * xboot's printf() writes to the running task's console, which needs the scheduler. This file
 * replaces it (it is compiled with the -Dprintf=xboot_printf rename): it still formats with
 * xboot's own vsnprintf, then writes the bytes to the host's stdout. */
#include <xboot.h>
#include <wboxtest.h>

extern long write(int fd, const void * buf, unsigned long n);	/* host libc (not renamed) */
void xboot_fuzz_initcalls(void);

int printf(const char * fmt, ...)
{
	char buf[SZ_4K];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if(n > (int)sizeof(buf) - 1)
		n = sizeof(buf) - 1;
	if(n > 0)
		write(1, buf, n);
	return n;
}

int main(int argc, char ** argv)
{
	xboot_fuzz_initcalls();
	wboxtest_run_all(1);
	printf("\r\nwboxtest done\r\n");
	return 0;
}
