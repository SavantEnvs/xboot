/* Host stand-ins for the kernel services the VFS/block/device layers call but that need a
 * scheduler, RTC or board config: the harness is single-threaded, so mutexes are no-ops; there
 * is no RTC, so wall-clock time is the epoch (keeps every run deterministic); logging is dropped;
 * settings fall back to their defaults. Plus the initcall runner (bounds from initcalls.ld). */
#include <xboot.h>
#include <xboot/initcall.h>
#include <time.h>

void mutex_init(struct mutex_t * m) { }
void mutex_lock(struct mutex_t * m) { }
void mutex_unlock(struct mutex_t * m) { }
int machine_logger(const char * fmt, ...) { return 0; }
const char * setting_get(const char * key, const char * def) { return def; }

int gettimeofday(struct timeval * tv, void * tz)
{
	if(tv)
	{
		tv->tv_sec = 0;
		tv->tv_usec = 0;
	}
	return 0;
}

extern initcall_t __initcall_start[];
extern initcall_t __initcall_end[];

/* ASan pads each instrumented global (here, each initcall pointer) with a zeroed redzone, so the
 * table has gaps: read it uninstrumented and skip the NULL padding. */
__attribute__((no_sanitize("address")))
void xboot_fuzz_initcalls(void)
{
	initcall_t * call;
	for(call = __initcall_start; call < __initcall_end; call++)
		if(*call)
			(*call)();
}
