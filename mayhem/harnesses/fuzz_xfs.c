/* Fuzz xboot's xfs asset layer (src/kernel/xfs: xfs.c, archiver.c, archiver-tar.c) through its
 * public API: the input is written as /in.tar on a ram filesystem, xfs_alloc() mounts it (the tar
 * archiver claims anything with the ustar magic), then every entry is walked, stat'ed, opened,
 * read, seeked and measured; xfs_free() and the file is removed again. xfs.c is the file upstream
 * commit 7334129970 ("Fix null pointer dereference") changed. */
#include <xboot.h>
#include <vfs/vfs.h>
#include <xfs/xfs.h>

void xboot_fuzz_initcalls(void);

static int budget;
static int depth;

static void visit(const char * dir, const char * name, void * data)
{
	struct xfs_context_t * ctx = data;
	struct xfs_file_t * f;
	char path[VFS_MAX_PATH];
	char buf[4096];
	s64_t len, n, total = 0;

	if(budget-- <= 0)
		return;
	snprintf(path, sizeof(path), "%s%s%s", dir, (dir[0] && dir[strlen(dir) - 1] != '/') ? "/" : "", name);
	if(xfs_isdir(ctx, path))
	{
		/* Bound the harness's own recursion (an entry like "a/." names its own directory). */
		if(depth < 16 && strlen(path) < VFS_MAX_PATH / 2)
		{
			depth++;
			xfs_walk(ctx, path, visit, ctx);
			depth--;
		}
	}
	else if(xfs_isfile(ctx, path) && (f = xfs_open_read(ctx, path)))
	{
		len = xfs_length(f);
		while(total < (1 << 20) && (n = xfs_read(f, buf, sizeof(buf))) > 0)
			total += n;
		if(len > 0)
		{
			xfs_seek(f, len / 2);
			xfs_read(f, buf, sizeof(buf));
			xfs_tell(f);
		}
		xfs_close(f);
	}
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static int ready;
	struct xfs_context_t * ctx;
	int fd;

	if(!ready)
	{
		do_init_vfs();
		xboot_fuzz_initcalls();
		if(vfs_mount(NULL, "/", "ram", 0) != 0)
			return 0;
		ready = 1;
	}
	fd = vfs_open("/in.tar", O_WRONLY | O_CREAT, 0644);
	if(fd < 0)
		return 0;
	vfs_write(fd, (void *)data, size);
	vfs_close(fd);
	budget = 4096;
	depth = 0;
	ctx = xfs_alloc("/in.tar", 0);
	if(ctx)
	{
		xfs_walk(ctx, "", visit, ctx);
		xfs_free(ctx);
	}
	vfs_unlink("/in.tar");
	return 0;
}
