// SPDX-License-Identifier: GPL-2.0
/* Standalone PID 1. No block mounts, shell, network or module loading. */
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define W 1220
#define H 2712
static uint32_t *screen;
static int pitch;
static const uint8_t font[][7] = {
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
 {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
 {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
 {14,17,17,15,1,1,14},
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {15,16,16,19,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
 {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},{0,0,0,0,0,6,6}
};

static void box(int x,int y,int w,int h,uint32_t c)
{
	if (!screen) return;
	for(int j=y<0?0:y;j<y+h && j<H;j++)
		for(int i=x<0?0:x;i<x+w && i<W;i++)
			screen[j*pitch+i]=c;
}

static void label(int y,int size,const char *s,uint32_t color)
{
	int x=(W-((int)strlen(s)*6-1)*size)/2;
	for(;*s;s++,x+=size*6) {
		const char *keys="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.";
		const char *p=strchr(keys,*s);
		if (!p) continue;
		for(int j=0;j<7;j++)
			for(int i=0;i<5;i++)
				if(font[p-keys][j] & (16>>i))
					box(x+i*size,y+j*size,size,size,color);
	}
}

static int framebuffer(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
	if(fd<0) return -1;
	if(ioctl(fd,FBIOGET_VSCREENINFO,&v)||ioctl(fd,FBIOGET_FSCREENINFO,&f)||
	   v.xres!=W||v.yres!=H||v.bits_per_pixel!=32||
	   f.line_length<W*4||f.line_length>8192||f.line_length%4||
	   f.smem_len<f.line_length*H) {
		close(fd);
		return -1;
	}
	/* Android kernels have no fbcon to commit the initial DRM mode. */
	v.activate=FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
	if(ioctl(fd,FBIOPUT_VSCREENINFO,&v)<0) {
		perror("fb set mode");
		close(fd);
		return -1;
	}
	if(ioctl(fd,FBIOBLANK,FB_BLANK_UNBLANK)<0)
		perror("fb unblank");
	void *addr=mmap(NULL,f.line_length*H,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
	close(fd);
	if(addr==MAP_FAILED) return -1;
	screen=addr;
	pitch=f.line_length/4;
	box(0,0,W,H,0xff101822);
	label(200,19,"ZIRCON",0xffffffff);
	label(415,11,"LINUX 6.12.52",0xff8bc9ff);
	label(560,9,"RAM DIAGNOSTIC",0xff99edcf);
	box(70,780,360,110,0xffef4557);
	box(430,780,360,110,0xff37ce82);
	box(790,780,360,110,0xff318dff);
	for(int i=110;i<=1110;i+=100)
		for(int j=1250;j<=2250;j+=100)
			box(i,j,6,6,0xff597284);
	label(2370,8,"POWER OFF REQUEST IN",0xffabbccc);
	printf("DIAG FB %ux%u stride=%u\n",v.xres,v.yres,f.line_length);
	return 0;
}

static int xmax,ymax;
static int touch_open(void)
{
	for (int i=0;i<64;i++) {
		char path[64],name[96]={0};
		struct input_absinfo x,y;
		snprintf(path,sizeof(path),"/dev/input/event%d",i);
		int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
		if(fd<0) continue;
		if(ioctl(fd,EVIOCGNAME(sizeof(name)-1),name)>0&&!strcmp(name,"goodix_ts")&&
		   !ioctl(fd,EVIOCGABS(ABS_MT_POSITION_X),&x)&&
		   !ioctl(fd,EVIOCGABS(ABS_MT_POSITION_Y),&y)&&
		   x.maximum>0&&y.maximum>0) {
			xmax=x.maximum; ymax=y.maximum;
			printf("DIAG INPUT %s %d %d\n",name,xmax,ymax);
			return fd;
		}
		close(fd);
	}
	return -1;
}

static void touch_read(int fd)
{
	static int slot,x[10],y[10],active[10],seen;
	struct input_event ev[64];
	ssize_t n=read(fd,ev,sizeof(ev));
	for(int i=0;i<n/(int)sizeof(*ev);i++) {
		int code=ev[i].code,v=ev[i].value;
		if(ev[i].type==EV_ABS) {
			if(code==ABS_MT_SLOT) slot=v;
			if(slot<0||slot>=10) continue;
			if(code==ABS_MT_TRACKING_ID) active[slot]=v>=0;
			if(code==ABS_MT_POSITION_X&&v>=0&&v<=xmax) x[slot]=(int64_t)v*(W-1)/xmax;
			if(code==ABS_MT_POSITION_Y&&v>=0&&v<=ymax) y[slot]=(int64_t)v*(H-1)/ymax;
		} else if(ev[i].type==EV_SYN&&code==SYN_REPORT) {
			for(int j=0;j<10;j++) if(active[j]) {
				box(x[j]-15,y[j]-15,31,31,0xff68f2bc);
				if(!seen++) {
					puts("DIAG TOUCH EVENT");
					box(0,995,W,125,0xff101822);
					label(1010,10,"TOUCH EVENT",0xff68f2bc);
				}
			}
		}
	}
}

int main(void)
{
	if(getpid()!=1) return 1;
	setbuf(stdout,NULL);
	mount("devtmpfs","/dev","devtmpfs",MS_NOSUID,NULL);
	mount("proc","/proc","proc",MS_NOSUID|MS_NOEXEC|MS_NODEV,NULL);
	mount("sysfs","/sys","sysfs",MS_NOSUID|MS_NOEXEC|MS_NODEV,NULL);
	puts("DIAG PID1 6.12 RAM ONLY");
	char model[128]={0};
	int f=open("/proc/device-tree/compatible",O_RDONLY);
	if(f>=0) { read(f,model,sizeof(model)-1); close(f); }
	int vm=!strcmp(model,"linux,dummy-virt");
	int duration=vm?3:60;
	struct pollfd input={.fd=-1,.events=POLLIN};
	struct timespec ts;
	clock_gettime(CLOCK_BOOTTIME,&ts);
	time_t start=ts.tv_sec;
	int prev=-1;
	for(;;) {
		clock_gettime(CLOCK_BOOTTIME,&ts);
		int left=duration-(ts.tv_sec-start);
		if(left<=0) break;
		if(left!=prev) {
			prev=left;
			if(!screen&&framebuffer()==0)
				label(1010,10,"WAITING FOR TOUCH",0xfffab857);
			if(input.fd<0) input.fd=touch_open();
			char s[16];
			snprintf(s,sizeof(s),"%d S",left);
			box(0,2480,W,120,0xff101822);
			label(2490,13,s,0xffffffff);
		}
		if(poll(&input,1,80)>0) {
			if(input.revents&POLLIN) touch_read(input.fd);
			if(input.revents&(POLLHUP|POLLERR|POLLNVAL)) {
				close(input.fd); input.fd=-1;
			}
		}
	}
	puts("DIAG END POWER OFF");
	reboot(RB_POWER_OFF);
	for(;;) pause();
}
