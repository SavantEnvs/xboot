/* Host stand-ins for the shell target. xboot's stdio writes to the running task's console, which
 * needs the scheduler; the harness has none, so printf() still formats (into a scratch buffer, with
 * xboot's own vsnprintf) and the console output is dropped. The scheduler/console/readline symbols
 * are only referenced by the "shell" command's task, which the harness unregisters at init. */
#include <xboot.h>
#include <console/console.h>
#include <shell/readline.h>

struct scheduler_t __sched[CONFIG_MAX_SMP_CPUS];

int printf(const char * fmt, ...)
{
	static char buf[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	return n;
}
int putchar(int c) { return c; }
FILE * __stdio_get_stdout(void) { return NULL; }
int fflush(FILE * f) { return 0; }
char * readline(const char * prompt) { return NULL; }
struct console_t * search_console(const char * name) { return NULL; }
struct console_t * search_first_console(void) { return NULL; }
struct task_t * task_create(struct scheduler_t * sched, const char * name, const char * fb, const char * input,
	task_func_t func, void * data, size_t stksz, int nice) { return NULL; }
void task_console(struct task_t * task, struct console_t * con) { }
