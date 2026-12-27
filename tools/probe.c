// SPDX-License-Identifier: GPL-2.0
/* PID 1 for the RAM-backed QEMU platform test only. No block mounts. */
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/reboot.h>
#include <sys/utsname.h>
#include <unistd.h>

static void list_bindings(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char dest[256];

	if (!d)
		return;
	while ((e = readdir(d))) {
		int n;
		if (!strstr(e->d_name, "mt6886") && !strstr(e->d_name, "clk-mt6886"))
			continue;
		int fd = openat(dirfd(d), e->d_name, O_DIRECTORY | O_RDONLY);
		if (fd < 0)
			continue;
		DIR *driver = fdopendir(fd);
		if (!driver) {
			close(fd);
			continue;
		}
		struct dirent *node;
		while ((node = readdir(driver))) {
			if (strncmp(node->d_name, "700", 3))
				continue;
			n = readlinkat(fd, node->d_name, dest, sizeof(dest));
			if (n > 0)
				printf("BOUND %s %s\n", e->d_name, node->d_name);
		}
		closedir(driver);
	}
	closedir(d);
}

static void show(const char *path, const char *tag)
{
	char line[1024];
	FILE *f = fopen(path, "r");
	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
		printf("%s %s", tag, line);
	fclose(f);
}

static long file_size(const char *path)
{
	struct stat st;

	return stat(path, &st) ? -1 : (long)st.st_size;
}

static void test_module(const char *name)
{
	int fd = open(name, O_RDONLY | O_CLOEXEC);

	if (fd < 0) {
		perror(name);
		return;
	}
	if (syscall(SYS_finit_module, fd, "", 0))
		perror(name);
	else
		printf("LOADED %s\n", name);
	close(fd);
}

static void test_fb(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	uint32_t test = 0xff37ae54, value = 0;
	int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);

	if (fd < 0) {
		perror("fb0");
		return;
	}
	if (!ioctl(fd, FBIOGET_VSCREENINFO, &v) && !ioctl(fd, FBIOGET_FSCREENINFO, &f) &&
	    v.xres == 1220 && v.yres == 2712 && v.bits_per_pixel == 32 &&
	    f.line_length >= 1220 * 4) {
		off_t end = 2711 * f.line_length + 1219 * 4;

		if (pwrite(fd, &test, sizeof(test), end) == 4 &&
		    pread(fd, &value, sizeof(value), end) == 4 && value == test)
			printf("FB_TEST %ux%u bpp=%u last_pixel=ok\n", v.xres, v.yres, v.bits_per_pixel);
	}
	close(fd);
}

int main(void)
{
	struct utsname u;

	if (getpid() != 1)
		return 1;
	setbuf(stdout, NULL);
	uname(&u);
	printf("INIT %s %s page=%ld\n", u.release, u.machine, sysconf(_SC_PAGESIZE));
	if (mount("sysfs", "/sys", "sysfs", 0, NULL))
		perror("sysfs");
	if (mount("proc", "/proc", "proc", 0, NULL))
		perror("proc");
	show("/sys/devices/system/cpu/online", "CPUS");
	show("/sys/firmware/devicetree/base/model", "MODEL");
	puts("");
	list_bindings("/sys/bus/platform/drivers");
	printf("RAMDISKS skyward=%ld init=%ld modules=%ld\n",
	       file_size("/skyward/system-init"), file_size("/init"),
	       file_size("/lib/modules/modules.load"));
	if (!mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL)) {
		show("/sys/kernel/debug/clk/uart_ck/clk_rate", "UART_HZ");
		show("/sys/kernel/debug/clk/ufs_ck/clk_rate", "UFS_HZ");
		show("/sys/kernel/debug/clk/mainpll/clk_rate", "MAINPLL_HZ");
		show("/sys/kernel/debug/pm_genpd/ufs0_shutdown/current_state", "UFS_PD");
	}
	test_fb();
	test_module("/test-zircon_touch_test.ko");
	test_module("/test-tee.ko");
	test_module("/test-optee.ko");
	test_module("/test-zircon_tee.ko");
	test_module("/test-mali_mgm.ko");
	test_module("/test-mali_prot_alloc.ko");
	test_module("/test-mali_kbase.ko");
	test_module("/test-zsmalloc.ko");
	test_module("/test-zram.ko");
	show("/sys/block/zram0/disksize", "ZRAM_BYTES");
	puts("INIT_DONE");
	reboot(RB_POWER_OFF);
	for (;;)
		pause();
}
