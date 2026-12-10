/* Fuzz xboot's shell command-line interpreter (src/kernel/shell/shell.c) through shell_system(),
 * the entry point the interactive shell task and scripts feed each line to: the quote / escape /
 * $VAR / ${VAR} state machine (shell_parser), ';' command splitting, command lookup and dispatch.
 *
 * Commands are allow-listed: the only commands linked are command.c's registry, the shell's own
 * "shell" command (unregistered again at init: it spawns a scheduler task) and the real "echo"
 * (src/kernel/command/cmd-echo.c), so no input can reach mw/md/go/mem/fdt or anything that writes
 * memory, files or the environment. The environment is set once at init and only read afterwards
 * (getenv in $VAR expansion), so each input's result depends only on that input.
 * shell_realpath() (the path canonicalizer the file commands use) is fed the same input. */
#include <xboot.h>
#include <command/command.h>
#include <shell/shell.h>

void xboot_fuzz_initcalls(void);

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static int ready;
	struct command_t * cmd;
	char fpath[VFS_MAX_PATH];
	char * line;

	if(!ready)
	{
		xboot_fuzz_initcalls();
		if((cmd = search_command("shell")))
			unregister_command(cmd);
		setenv("HOME", "/home", 1);
		setenv("PATH", "/bin:/usr/bin", 1);
		setenv("A", "echo a b", 1);
		setenv("EMPTY", "", 1);
		ready = 1;
	}
	/* shell_system() takes a NUL-terminated C string. */
	line = malloc(size + 1);
	if(!line)
		return 0;
	memcpy(line, data, size);
	line[size] = '\0';
	shell_system(line);
	shell_realpath(line, fpath);
	free(line);
	return 0;
}
