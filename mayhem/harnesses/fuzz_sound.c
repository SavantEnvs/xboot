/* Fuzz xboot's own WAV loader (sound_alloc_from_xfs_wav in src/kernel/sound/sound.c) through its
 * public entry point sound_alloc_from_xfs(), the call apps use to load a sound asset: the RIFF/fmt/data
 * header checks, the 8/16-bit mono/stereo sample conversion and sound_resample. The input is written
 * to a ram filesystem directory as /snd/a.wav (the loader dispatches on the extension), the directory
 * is opened with xfs_alloc() (src/kernel/xfs/archiver-dir.c) and the file is loaded.
 * The OGG path is deliberately not fed: it is a thin wrapper over the vendored stb_vorbis decoder
 * (external/stb_vorbis-1.21), third-party code that would take the whole budget and report its own
 * defects, not xboot's. The file and the xfs context are removed again after every input. */
#include <xboot.h>
#include <vfs/vfs.h>
#include <xfs/xfs.h>
#include <sound/sound.h>

void xboot_fuzz_initcalls(void);

static int put(const char * path, const uint8_t * data, size_t size)
{
	int fd = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if(fd < 0)
		return -1;
	vfs_write(fd, (void *)data, size);
	vfs_close(fd);
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
	static int ready;
	struct xfs_context_t * ctx;
	struct sound_t * snd;

	if(!ready)
	{
		do_init_vfs();
		xboot_fuzz_initcalls();
		if(vfs_mount(NULL, "/", "ram", 0) != 0 || vfs_mkdir("/snd", 0755) != 0)
			return 0;
		ready = 1;
	}
	if(put("/snd/a.wav", data, size) == 0)
	{
		ctx = xfs_alloc("/snd", 0);
		if(ctx)
		{
			if((snd = sound_alloc_from_xfs(ctx, "a.wav")))
				sound_free(snd);
			xfs_free(ctx);
		}
	}
	vfs_unlink("/snd/a.wav");
	return 0;
}
