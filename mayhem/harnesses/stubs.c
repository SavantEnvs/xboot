/* Host stand-ins for the two kernel services the pure-library code (libc, libm, libx)
 * references: the monotonic clock (rand seeding) and the per-task errno slot. */
#include <types.h>
#include <stdint.h>
long long ktime_get(void) { return 0; }
static int xboot_fuzz_errno;
int * __task_errno_location(void) { return &xboot_fuzz_errno; }
