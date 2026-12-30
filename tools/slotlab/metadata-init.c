// SPDX-License-Identifier: GPL-2.0
/* Offline PID 1 for a disposable QEMU F2FS image only. */
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
int main(void) {
	if (getpid() != 1)
		return 1;
	setbuf(stdout, NULL);
	char model[100] = {0};
	if (mount("proc", "/proc", "proc", 0, 0))
		goto end;
	mount("sysfs", "/sys", "sysfs", 0, 0);
	FILE *f = fopen("/proc/device-tree/compatible", "r");
	if (!f)
		goto end;
	fread(model, 1, 99, f);
	fclose(f);
	if (strcmp(model, "linux,dummy-virt"))
		goto end;
	if (mount("devtmpfs", "/dev", "devtmpfs", 0, 0))
		goto end;
	mkdir("/metadata", 0700);
	for (int i = 0; i < 100 && access("/dev/vda", F_OK); i++)
		usleep(10000);
	if (mount("/dev/vda", "/metadata", "f2fs",
		  MS_NODEV | MS_NOEXEC | MS_NOSUID, 0)) {
		perror("mount");
		goto end;
	}
	const char *context = "u:object_r:metadata_file:s0";
	if (setxattr("/metadata", "security.selinux", context,
		     strlen(context) + 1, 0))
		perror("label");
	char ctx[256] = {0};
	if (getxattr("/metadata", "security.selinux", ctx, sizeof(ctx)) < 0)
		perror("read");
	printf("ROOT %s\n", ctx);
	sync();
	if (umount("/metadata"))
		perror("unmount");
end:
	reboot(RB_POWER_OFF);
	for (;;)
		pause();
}
