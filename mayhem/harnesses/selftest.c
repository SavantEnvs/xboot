/* Known-answer self-test of the public APIs the fuzzers drive (JSON, URI, UTF-8, base64, GNSS NMEA).
 * Prints "PASS <name>" / "FAIL <name>" per check; mayhem/test.sh counts them. */
#include <types.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <malloc.h>
#include <json.h>
#include <uri.h>
#include <charset.h>
#include <base64.h>

#include <gnss/gnss.h>
#include <block/block.h>
#include <vfs/vfs.h>

extern int puts(const char * s);	/* host libc (not renamed) */
extern int open(const char * path, int flags, ...);
extern long read(int fd, void * buf, unsigned long n);
extern int close(int fd);
void xboot_fuzz_initcalls(void);

static int failures;

static void check(const char * name, int ok)
{
	char line[256];
	snprintf(line, sizeof(line), "%s %s", ok ? "PASS" : "FAIL", name);
	puts(line);
	if(!ok)
		failures++;
}

static struct json_value_t * obj_get(struct json_value_t * o, const char * key)
{
	unsigned int i;
	if(!o || o->type != JSON_OBJECT)
		return NULL;
	for(i = 0; i < o->u.object.length; i++)
		if(strcmp(o->u.object.values[i].name, key) == 0)
			return o->u.object.values[i].value;
	return NULL;
}

static void test_json(void)
{
	const char * doc = "{\"name\":\"xboot\",\"n\":42,\"pi\":3.5,\"ok\":true,\"arr\":[1,2,3],\"nil\":null,\"esc\":\"a\\u00e9\\n\"}";
	char err[512];
	struct json_value_t * v = json_parse(doc, strlen(doc), err);
	struct json_value_t * x;
	check("json_parse_object", v && v->type == JSON_OBJECT && v->u.object.length == 7);
	x = obj_get(v, "name");
	check("json_string", x && x->type == JSON_STRING && strcmp(x->u.string.ptr, "xboot") == 0);
	x = obj_get(v, "n");
	check("json_integer", x && x->type == JSON_INTEGER && x->u.integer == 42);
	x = obj_get(v, "pi");
	check("json_double", x && x->type == JSON_DOUBLE && x->u.dbl > 3.49 && x->u.dbl < 3.51);
	x = obj_get(v, "ok");
	check("json_boolean", x && x->type == JSON_BOOLEAN && x->u.boolean == 1);
	x = obj_get(v, "arr");
	check("json_array", x && x->type == JSON_ARRAY && x->u.array.length == 3 && x->u.array.values[2]->u.integer == 3);
	x = obj_get(v, "nil");
	check("json_null", x && x->type == JSON_NULL);
	x = obj_get(v, "esc");
	check("json_escape", x && x->type == JSON_STRING && strcmp(x->u.string.ptr, "a\xc3\xa9\n") == 0);
	if(v)
		json_free(v);
	v = json_parse("{\"a\":", 5, err);
	check("json_reject_truncated", v == NULL && strlen(err) > 0);
	if(v)
		json_free(v);
}

static int streq(const char * a, const char * b)
{
	if(!a || !b)
		return a == b;
	return strcmp(a, b) == 0;
}

static void test_uri(void)
{
	struct uri_t * u = uri_alloc("http://user:pw@example.com:8080/a/b?x=1#frag");
	check("uri_scheme", u && streq(u->scheme, "http"));
	check("uri_userinfo", u && streq(u->user, "user") && streq(u->pass, "pw"));
	check("uri_host_port", u && streq(u->host, "example.com") && u->port == 8080);
	check("uri_path_query_fragment", u && streq(u->path, "/a/b") && streq(u->query, "x=1") && streq(u->fragment, "frag"));
	if(u)
		uri_free(u);
}

static void test_charset(void)
{
	const char * s = "A\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80";	/* A, U+00E9, U+4E2D, U+1F600 */
	uint32_t * ucs = NULL;
	uint16_t w[16];
	const char * end;
	ssize_t n;
	char * back;
	check("utf8_strlen", utf8_strlen(s) == 4);
	check("utf8_is_valid", utf8_is_valid(s, strlen(s)) && !utf8_is_valid("\xc3\x28", 2));
	n = utf8_to_ucs4_alloc(s, &ucs, NULL);
	check("utf8_to_ucs4", n == 4 && ucs && ucs[0] == 'A' && ucs[1] == 0xe9 && ucs[2] == 0x4e2d && ucs[3] == 0x1f600);
	back = (n == 4) ? ucs4_to_utf8_alloc(ucs, n) : NULL;
	check("ucs4_to_utf8_roundtrip", back && strcmp(back, s) == 0);
	check("ucs4_width", ucs4_width(0x4e2d) == 2 && ucs4_width('A') == 1);
	n = utf8_to_utf16(w, 16, s, strlen(s), &end);
	check("utf8_to_utf16_bmp", n == 5 && w[0] == 'A' && w[1] == 0xe9 && w[2] == 0x4e2d);
	free(back);
	free(ucs);
}

static void test_base64(void)
{
	char out[64];
	int n = base64_encode("hello!!", 7, out);
	check("base64_encode", strcmp(out, "aGVsbG8hIQ==") == 0);
	n = base64_decode("aGVsbG8hIQ==", 12, out);
	check("base64_decode", n == 7 && memcmp(out, "hello!!", 7) == 0);
}

/* ---- GNSS NMEA: feed known GGA/RMC sentences through gnss_refresh() ---- */
static const char * nmea_in;
static int nmea_read(struct gnss_t * nav, void * buf, int count)
{
	int n = strlen(nmea_in);
	if(n > count)
		n = count;
	memcpy(buf, nmea_in, n);
	nmea_in += n;
	return n;
}

static void test_gnss(void)
{
	static struct gnss_t nav;
	nmea_in = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n"
		"$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n";
	nav.name = "selftest";
	nav.read = nmea_read;
	check("gnss_refresh", gnss_refresh(&nav) == 1);
	check("gnss_gga_position", nav.nmea.latitude > 48.1172 && nav.nmea.latitude < 48.1174 &&
		nav.nmea.longitude > 11.5166 && nav.nmea.longitude < 11.5167 && nav.nmea.used == 8);
	check("gnss_rmc_date", nav.nmea.utc.day == 23 && nav.nmea.utc.month == 3 &&
		nav.nmea.utc.hour == 12 && nav.nmea.utc.minute == 35 && nav.nmea.utc.second == 19);
}

/* ---- filesystems (FAT short names are reported in lower case): mount each committed seed image through the VFS and read known files ---- */
static u8_t * img;
static u64_t imgsz;
static u64_t blk_cap(struct block_t * b) { return imgsz; }
static u64_t blk_rd(struct block_t * b, u8_t * buf, u64_t off, u64_t cnt)
{
	if(off >= imgsz) return 0;
	if(cnt > imgsz - off) cnt = imgsz - off;
	memcpy(buf, img + off, cnt);
	return cnt;
}
static u64_t blk_wr(struct block_t * b, u8_t * buf, u64_t off, u64_t cnt) { return 0; }
static void blk_sync(struct block_t * b) { }
static struct block_t blk = { .name = "selftest", .capacity = blk_cap, .read = blk_rd, .write = blk_wr, .sync = blk_sync };

static int load(const char * path)
{
	static u8_t buf[1 << 20];
	int fd = open(path, 0);
	long n, t = 0;
	if(fd < 0)
		return 0;
	while((n = read(fd, buf + t, sizeof(buf) - t)) > 0)
		t += n;
	close(fd);
	img = buf;
	imgsz = t;
	return t > 0;
}

static int file_is(const char * path, const char * want)
{
	char buf[256];
	int fd = vfs_open(path, O_RDONLY, 0);
	u64_t n;
	if(fd < 0)
		return 0;
	n = vfs_read(fd, buf, sizeof(buf) - 1);
	vfs_close(fd);
	if(n >= sizeof(buf))
		return 0;
	buf[n] = 0;
	return strcmp(buf, want) == 0;
}

static void test_fs(const char * dir, const char * fs, const char * image, const char * hello, const char * nested)
{
	char path[512], name[64];
	struct vfs_stat_t st;
	int ok;
	snprintf(path, sizeof(path), "%s/%s/testsuite/%s", dir, fs, image);
	snprintf(name, sizeof(name), "%s_mount", fs);
	ok = load(path) && vfs_mount("selftest", "/", fs, MOUNT_RO) == 0;
	check(name, ok);
	if(!ok)
		return;
	snprintf(name, sizeof(name), "%s_read_file", fs);
	check(name, file_is("/hello.txt", hello + 1));
	snprintf(name, sizeof(name), "%s_subdir", fs);
	check(name, vfs_stat(nested[0] == 'S' ? "/sub" : "/dir", &st) == 0 && S_ISDIR(st.st_mode)
		&& file_is(nested[0] == 'S' ? "/sub/a.txt" : "/dir/a.txt", nested + 1));
	vfs_unmount("/");
}

int main(int argc, char ** argv)
{
	const char * dir = argc > 1 ? argv[1] : "mayhem";
	test_json();
	test_uri();
	test_charset();
	test_base64();
	test_gnss();
	do_init_vfs();
	xboot_fuzz_initcalls();
	register_block(&blk, NULL);
	test_fs(dir, "fat", "fat12.img", "Hhello from xboot fat\n", "Snested file\n");
	test_fs(dir, "tar", "ustar.tar", "hhello from xboot tar\n", "dnested file\n");
	test_fs(dir, "cpio", "newc.cpio", "hhello from xboot cpio\n", "dnested file\n");
	test_fs(dir, "ext4", "ext2.img", "hhello from xboot tar\n", "dnested file\n");
	return failures ? 1 : 0;
}
