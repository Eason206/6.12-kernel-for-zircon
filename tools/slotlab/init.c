// SPDX-License-Identifier: GPL-2.0
/* PID 1 only for the diskless QEMU slot test. */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/utsname.h>
#include <unistd.h>

static int readfile(const char *path, char *buf, size_t len)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -1;
	int n = read(fd, buf, len - 1);
	close(fd);
	if (n >= 0)
		buf[n] = 0;
	return n;
}

static void dump_pstore(void)
{
	if (mount("pstore", "/sys/fs/pstore", "pstore", MS_RDONLY, NULL)) {
		perror("pstore");
		return;
	}
	DIR *dir = opendir("/sys/fs/pstore");
	if (!dir)
		return;
	struct dirent *ent;
	int count = 0;
	while ((ent = readdir(dir))) {
		if (ent->d_name[0] == '.')
			continue;
		int fd = openat(dirfd(dir), ent->d_name, O_RDONLY | O_NOFOLLOW);
		if (fd < 0)
			continue;
		char buf[4096];
		ssize_t n;
		printf("PSTORE_BEGIN %s\n", ent->d_name);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			fwrite(buf, 1, n, stdout);
		close(fd);
		printf("\nPSTORE_END %s\n", ent->d_name);
		count++;
	}
	closedir(dir);
	printf("PSTORE_COUNT %d\n", count);
}

int main(void)
{
	if (getpid() != 1)
		return 1;
	setbuf(stdout, NULL);
	if (mount("proc", "/proc", "proc", 0, NULL) ||
	    mount("sysfs", "/sys", "sysfs", 0, NULL))
		return 2;
	char model[128], args[4096], cpu[80];
	if (readfile("/proc/device-tree/compatible", model, sizeof(model)) < 0 ||
	    strcmp(model, "linux,dummy-virt") ||
	    readfile("/proc/cmdline", args, sizeof(args)) < 0 ||
	    readfile("/sys/devices/system/cpu/online", cpu, sizeof(cpu)) < 0)
		return 3;
	struct utsname u;
	uname(&u);
	printf("SLOTLAB release=%s page=%ld cpus=%s", u.release, sysconf(_SC_PAGESIZE), cpu);
	for (int i = 0; i < 8; i++) {
		char path[128], package[20], capacity[20];
		snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/topology/physical_package_id", i);
		if (readfile(path, package, sizeof(package)) < 1)
			continue;
		snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpu_capacity", i);
		if (readfile(path, capacity, sizeof(capacity)) < 1)
			strcpy(capacity, "unknown");
		package[strcspn(package, "\n")] = 0;
		capacity[strcspn(capacity, "\n")] = 0;
		printf("CPU%d package=%s capacity=%s\n", i, package, capacity);
	}
	printf("UFS_HANDOFF_BOUND=%d\n",
	       !access("/sys/bus/platform/drivers/mt6886-ufs-handoff/70022000.power-controller", F_OK));
	dump_pstore();
	if (strstr(args, "slotlab.fail=userspace")) {
		puts("INJECT PID1 exit");
		return 42;
	}
	if (strstr(args, "slotlab.fail=hang")) {
		puts("INJECT stalled PID1");
		for (;;) pause();
	}
	puts("SLOTLAB_OK");
	reboot(RB_POWER_OFF);
	for (;;) pause();
}
