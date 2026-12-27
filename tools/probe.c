// SPDX-License-Identifier: GPL-2.0
/* PID 1 for the RAM-backed QEMU platform test only. No block mounts. */
#include <dirent.h>
#include <fcntl.h>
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
	test_module("/test-zsmalloc.ko");
	test_module("/test-zram.ko");
	show("/sys/block/zram0/disksize", "ZRAM_BYTES");
	puts("INIT_DONE");
	reboot(RB_POWER_OFF);
	for (;;)
		pause();
}
