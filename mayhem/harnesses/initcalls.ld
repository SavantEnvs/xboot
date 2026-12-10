/* Collect xboot's initcall tables (include/xboot/initcall.h) in level order, as the real
 * xboot.ld does, so the harness can run the filesystems' own registration functions. */
SECTIONS
{
	.xboot_initcalls : {
		__initcall_start = .;
		KEEP(*(.initcall_0.text)) KEEP(*(.initcall_1.text)) KEEP(*(.initcall_2.text))
		KEEP(*(.initcall_3.text)) KEEP(*(.initcall_4.text)) KEEP(*(.initcall_5.text))
		KEEP(*(.initcall_6.text)) KEEP(*(.initcall_7.text)) KEEP(*(.initcall_8.text))
		KEEP(*(.initcall_9.text))
		__initcall_end = .;
	}
}
INSERT AFTER .data;
