/* Fuzz an xboot filesystem driver (src/kernel/vfs/<FSNAME>) through the VFS public API:
 * the input is a disk image served by a registered block device; vfs_mount() it read-only,
 * walk every directory (vfs_opendir/readdir/stat), open and read every regular file, then
 * vfs_unmount(). Built once per filesystem with -DFSNAME="fat" / "tar" / "cpio" / "ext4". */
#include <xboot.h>
#include <block/block.h>
#include <vfs/vfs.h>

#ifndef FSNAME
#error "build with -DFSNAME=\"fat\" (or tar, cpio, ext4)"
#endif

void xboot_fuzz_initcalls(void);

static const u8_t * img_data;
static u64_t img_size;

static u64_t img_capacity(struct block_t * blk) { return img_size; }

static u64_t img_read(struct block_t * blk, u8_t * buf, u64_t offset, u64_t count)
{
	if(offset >= img_size)
		return 0;
	if(count > img_size - offset)
		count = img_size - offset;
	memcpy(buf, img_data + offset, count);
	return count;
}

/* Mounted read-only: a write is never expected; refuse it. */
static u64_t img_write(struct block_t * blk, u8_t * buf, u64_t offset, u64_t count) { return 0; }
static void img_sync(struct block_t * blk) { }

static struct block_t img_blk = {
	.name = "fuzzblk",
	.capacity = img_capacity,
	.read = img_read,
	.write = img_write,
	.sync = img_sync,
};

static int budget;

static void walk(const char * dir, int depth)
{
	struct vfs_dirent_t d;
	struct vfs_stat_t st;
	char path[VFS_MAX_PATH];
	char buf[4096];
	int fd, f;
	u64_t total;

	if(depth > 16 || (fd = vfs_opendir(dir)) < 0)
		return;
	while(budget-- > 0 && vfs_readdir(fd, &d) >= 0)
	{
		if(!strcmp(d.d_name, ".") || !strcmp(d.d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s/%s", strcmp(dir, "/") ? dir : "", d.d_name);
		if(vfs_stat(path, &st) < 0)
			continue;
		if(S_ISDIR(st.st_mode))
			walk(path, depth + 1);
		else if((f = vfs_open(path, O_RDONLY, 0)) >= 0)
		{
			total = 0;
			while(total < (1 << 20))
			{
				u64_t n = vfs_read(f, buf, sizeof(buf));
				if(n == 0 || n > sizeof(buf))
					break;
				total += n;
			}
			vfs_close(f);
		}
	}
	vfs_closedir(fd);
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static int ready;

	if(!ready)
	{
		do_init_vfs();
		xboot_fuzz_initcalls();
		if(!register_block(&img_blk, NULL))
			return 0;
		ready = 1;
	}
	img_data = data;
	img_size = size;
	budget = 4096;
	if(vfs_mount("fuzzblk", "/", FSNAME, MOUNT_RO) == 0)
	{
		walk("/", 0);
		vfs_unmount("/");
	}
	img_data = NULL;
	img_size = 0;
	return 0;
}
