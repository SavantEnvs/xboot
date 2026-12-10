/* Fuzz xboot's partition-table parsers (src/driver/block/partition: mbr.c incl. the extended
 * partition chain, gpt.c) through partition_parse() on a registered block device serving the input
 * as a disk image. Every sub-block it registers is read through the block layer, then all are
 * unregistered again so the next input starts from the same state. */
#include <xboot.h>
#include <block/block.h>
#include <block/partition.h>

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

static u64_t img_write(struct block_t * blk, u8_t * buf, u64_t offset, u64_t count) { return 0; }
static void img_sync(struct block_t * blk) { }

static struct block_t img_blk = {
	.name = "fuzzdisk",
	.capacity = img_capacity,
	.read = img_read,
	.write = img_write,
	.sync = img_sync,
};

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static int ready;
	char name[64];
	struct block_t * sub;
	u8_t buf[512];
	int i;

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
	partition_parse(&img_blk);
	for(i = 0; i < 64; i++)
	{
		snprintf(name, sizeof(name), "%s.p%d", img_blk.name, i);
		if((sub = search_block(name)))
		{
			block_capacity(sub);
			block_read(sub, buf, 0, sizeof(buf));
		}
	}
	unregister_sub_block(&img_blk);
	img_data = NULL;
	img_size = 0;
	return 0;
}
