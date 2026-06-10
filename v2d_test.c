/*
* V2D test for Spacemit
* Copyright (C) 2023 Spacemit Co., Ltd.
*
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <pthread.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sched.h>
#include <sys/mman.h>
#include <time.h>
#include <sys/cdefs.h>
#include <sys/sysinfo.h>
#include <sys/ioctl.h>
#include "v2d_api.h"
#include "v2d_type.h"
#include "dmabufheap/BufferAllocatorWrapper.h"

char *pFbcCase0Layer0H = "/usr/share/v2d/320_240_yuv_s0_header.fbc";
char *pFbcCase0Layer0B = "/usr/share/v2d/320_240_yuv_s0_payload.fbc";
char *pFbcCase0Header  = "/usr/share/v2d/adv_320_240_rgb888_s1_header.fbc";
char *pFbcCase0Body    = "/usr/share/v2d/adv_320_240_rgb888_s1_payload.fbc";
char *pFbcCase0Raw     = "/usr/share/v2d/adv_320_240_rgb888.raw";
char *pRawData         = "/usr/share/v2d/320_240_bt601_n.yuv";
char *pNV12Data         = "/usr/share/v2d/1920_1080_bt601_nv12.yuv";
char *pNV12Data128  = "/usr/share/v2d/128_128_bt601_nv12.yuv";
char *pNV12Data1024         = "/usr/share/v2d/1024_1024_bt601_nv12.yuv";
char *pNV12Data4096         = "/usr/share/v2d/4096_2304_bt601_nv12.yuv";
char *pBGRA8888Data         = "/usr/share/v2d/1920_1080_bgra8888.rgb";
char *pBGRA8888Data90         = "/usr/share/v2d/1080_1920_bgra8888_90.rgb";
char *pBGRA8888Data180         = "/usr/share/v2d/1080_1920_bgra8888_180.rgb";
char *pBGRA8888Data270         = "/usr/share/v2d/1080_1920_bgra8888_270.rgb";
char *pBGRA8888DataDither      = "/usr/share/v2d/1920_1080_bgra8888_dither.rgb";
char *pBGRA8888DataFlip         = "/usr/share/v2d/1920_1080_bgra8888_flip.rgb";
char *pBGRA8888DataMirror       = "/usr/share/v2d/1920_1080_bgra8888_mirror.rgb";
char *pRGB565Data         = "/usr/share/v2d/1920_1080_rgb565.rgb";
char *pRGB888Data         = "/usr/share/v2d/1920_1080_rgb888.rgb";
char *pARGB8888Data         = "/usr/share/v2d/1920_1080_argb8888.rgb";
char *pBGRAData128        = "/usr/share/v2d/128_128_bgra8888.rgb";
char *pBGRAData1024         = "/usr/share/v2d/1024_1024_bgra8888.rgb";
char *pBGRAData4096         = "/usr/share/v2d/4096_2304_bgra8888.rgb";
char *pNv2LayDst            ="/usr/share/v2d/v2d_nv12_2layer_output.yuv";
char *sysfile          = "/sys/bus/platform/devices/c0100000.v2d/clkrate";

typedef struct {
	int width;
	int height;
	V2D_ROTATE_ANGLE_E rotate;
	V2D_CSC_MODE_E csc_mode;
	V2D_COLOR_FORMAT_E src_format;
	V2D_COLOR_FORMAT_E dst_format;
	int dst_width;
	int dst_height;
	const char *input_file;
	const char *output_file;
	const char *test_name;
} v2d_test_config_t;

static int get_pixel_size(V2D_COLOR_FORMAT_E format)
{
	switch (format) {
		case V2D_COLOR_FORMAT_RGB565: return 2;
		case V2D_COLOR_FORMAT_RGB888: return 3;
		case V2D_COLOR_FORMAT_RGBA8888:
		case V2D_COLOR_FORMAT_BGRA8888:
		case V2D_COLOR_FORMAT_ARGB8888: return 4;
		case V2D_COLOR_FORMAT_NV12: return 3; // 特殊处理
		default: return 4;
	}
}

struct v2d_alloc_dma_buf {
	int fd;	/* fd */
	uint32_t flags;	/* flags to map with */
	uint64_t size; /* size */
};
BufferAllocator* bufferAllocator = NULL;

#define ALIGN_UP(size, shift) (((size+shift-1)/shift)*shift)
#define PAGESIZE (4096)

static int write_sysfile(const char *file, const char *str)
{
        int fd;

        if ((fd = open(file, O_WRONLY)) < 0) {
                printf("failed to open %s\n", file);
                return -errno;
        }
        write(fd, str, strlen(str));
        close(fd);

        return 0;
}

int readFile(char *pFileName, void* pBuff)
{
	int ret = 0;
	unsigned int filesize = 0;

	FILE* pImageFile = fopen(pFileName, "rb");
	if (!pImageFile)
	{
		printf("Error in read %s,file not found\n", pFileName);
		return -1;
	}
	fseek(pImageFile, 0, SEEK_END);
	filesize = ftell(pImageFile);
	fseek(pImageFile, 0, SEEK_SET);
	size_t elementsRead = fread(pBuff, filesize, 1, pImageFile);
	fclose(pImageFile);

	return ret;
}

int writeFile(char *pFileName, int size, void* pBuff)
{
	int ret = 0;
	unsigned int filesize = 0;

	FILE* pImageFile = fopen(pFileName, "wb");
	if (!pImageFile)
	{
		printf("Error in read %s,file not found\n", pFileName);
		return -1;
	}
	size_t elementsRead = fwrite(pBuff, size, 1, pImageFile);
	fclose(pImageFile);

	return ret;
}
void createAllocator()
{
	if (bufferAllocator == NULL) {
		bufferAllocator = CreateDmabufHeapBufferAllocator();
	}
}
void destroyAllocator()
{
	if (bufferAllocator) {
		FreeDmabufHeapBufferAllocator(bufferAllocator);
		bufferAllocator = NULL;
	}
}

int v2d_yuv2rgb_test(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stForeGround, stDst;
	V2D_AREA_S stBackGroundRect, stForeGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pLayer1, *pDst;
	unsigned int mapsize0, mapsize1, mapsize2;

	V2DLOGD("v2d yuv2rgb test start\n");
	in.size    = (1920*1080*3) / 2;
	out.size   = 1920*1080*4;
	mapsize0   = ALIGN_UP(in.size,  PAGESIZE);
	mapsize2   = ALIGN_UP(out.size, PAGESIZE);

	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer0 failed\n");
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}
	ret = readFile(pNV12Data, pLayer0);
	memset(pDst, 0,  ALIGN_UP(out.size, PAGESIZE));
	//config layer0
	enBackRotate  = V2D_ROT_0;
	enBackCSCMode = V2D_CSC_MODE_BT709NARROW_2_RGB;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 0;
	stBackGround.fd         = in.fd;
	stBackGround.offset     = 1920*1080;
	stBackGround.w          = 1920;
	stBackGround.h          = 1080;
	stBackGround.stride     = 1920;
	stBackGround.format     = V2D_COLOR_FORMAT_NV12;
	stBackGroundRect.x      = 0;
	stBackGroundRect.y      = 0;
	stBackGroundRect.w      = 1920;
	stBackGroundRect.h      = 1080;
	//config layer1
	enForeRotate  = V2D_ROT_0;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	//config output
	dither        = V2D_NO_DITHER;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 0x00;
	stDst.w          = 1920;
	stDst.h          = 1080;
	stDst.stride     = 1920*4;
	stDst.format     = V2D_COLOR_FORMAT_BGRA8888;
	stDstRect.x      = 0;
	stDstRect.y      = 0;
	stDstRect.w      = 1920;
	stDstRect.h      = 1080;
	//config blend layer
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = 1920;
	stBlendConf.blendlayer[0].blend_area.h = 1080;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}

	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst,
								&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
	}

	readFile(pBGRA8888Data, tmp);
	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	for (i=0; i<out.size/4; i++) {
		if (*(expect+i) != *(real+i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
			ret = 1;
			break;
		}
	}
	munmap(pLayer0, mapsize0);
	munmap(pDst,    mapsize2);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d yuv2rgb test case failed!":"v2d yuv2rgb test case successful!");

	return ret;
}

int v2d_yuv2rgb_dither_test(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stForeGround, stDst;
	V2D_AREA_S stBackGroundRect, stForeGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pLayer1, *pDst;
	unsigned int mapsize0, mapsize1, mapsize2;

	V2DLOGD("v2d yuv2rgb dither test start\n");
	in.size    = (1920*1080*3) / 2;
	out.size   = 1920*1080*4;
	mapsize0   = ALIGN_UP(in.size,  PAGESIZE);
	mapsize2   = ALIGN_UP(out.size, PAGESIZE);

	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer0 failed\n");
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}
	ret = readFile(pNV12Data, pLayer0);
	memset(pDst, 0,  ALIGN_UP(out.size, PAGESIZE));
	//config layer0
	enBackRotate  = V2D_ROT_0;
	enBackCSCMode = V2D_CSC_MODE_BT709NARROW_2_RGB;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 0;
	stBackGround.fd         = in.fd;
	stBackGround.offset     = 1920*1080;
	stBackGround.w          = 1920;
	stBackGround.h          = 1080;
	stBackGround.stride     = 1920;
	stBackGround.format     = V2D_COLOR_FORMAT_NV12;
	stBackGroundRect.x      = 0;
	stBackGroundRect.y      = 0;
	stBackGroundRect.w      = 1920;
	stBackGroundRect.h      = 1080;
	//config layer1
	enForeRotate  = V2D_ROT_0;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	//config output
	dither        = V2D_DITHER_4X4;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 0x00;
	stDst.w          = 1920;
	stDst.h          = 1080;
	stDst.stride     = 1920*4;
	stDst.format     = V2D_COLOR_FORMAT_BGRA8888;
	stDstRect.x      = 0;
	stDstRect.y      = 0;
	stDstRect.w      = 1920;
	stDstRect.h      = 1080;
	//config blend layer
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = 1920;
	stBlendConf.blendlayer[0].blend_area.h = 1080;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}

	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst,
								&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
	}

	// ret = writeFile(pBGRA8888DataDither, out.size, pDst);
	// if (ret != 0) {
	// 	V2DLOGD("Failed to save result file: %s\n", pBGRA8888DataDither);
	// } else {
	// 	V2DLOGD("Result saved to %s, size: %d bytes\n", pBGRA8888DataDither, out.size);
	// }

	readFile(pBGRA8888DataDither, tmp);
	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	for (i=0; i<out.size/4; i++) {
		if (*(expect+i) != *(real+i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
			ret = 1;
			break;
		}
	}
	munmap(pLayer0, mapsize0);
	munmap(pDst,    mapsize2);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d yuv2rgb dither test case failed!":"v2d yuv2rgb dither test case successful!");

	return ret;
}

int v2d_adv(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stForeGround, stDst;
	V2D_AREA_S stBackGroundRect, stForeGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pLayer1, *pDst;
	unsigned int mapsize0, mapsize1, mapsize2;

	V2DLOGD("v2d adv test start\n");
	in.size    = 115200+4800;
	out.size   = 320*240*3+4800;
	mapsize0   = ALIGN_UP(in.size,  PAGESIZE);
	mapsize2   = ALIGN_UP(out.size, PAGESIZE);
	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer0 failed\n");
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}
	ret = readFile(pFbcCase0Layer0H, pLayer0);	
	ret = readFile(pFbcCase0Layer0B,  pLayer0+4800);
	memset(pDst, 0,  ALIGN_UP(out.size, PAGESIZE));	
	//config layer0
	enBackRotate  = V2D_ROT_MIRROR;
	enBackCSCMode = V2D_CSC_MODE_BT601NARROW_2_RGB;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 1;
	stBackGround.fd         = 0;
	stBackGround.offset     = 0;
	stBackGround.w          = 320;
	stBackGround.h          = 240;
	stBackGround.stride     = 320;
	stBackGround.format     = V2D_COLOR_FORMAT_NV12;
	stBackGroundRect.x      = 0;
	stBackGroundRect.y      = 0;
	stBackGroundRect.w      = 320;
	stBackGroundRect.h      = 240;
	stBackGround.fbcDecInfo.fd          = in.fd;	
	stBackGround.fbcDecInfo.bboxLeft    = 0;
	stBackGround.fbcDecInfo.bboxTop     = 0;
	stBackGround.fbcDecInfo.bboxRight   = 319;
	stBackGround.fbcDecInfo.bboxBottom  = 239;
	stBackGround.fbcDecInfo.enFbcdecFmt = FBC_DECODER_FORMAT_NV12;
	stBackGround.fbcDecInfo.is_split    = 0;
	stBackGround.fbcDecInfo.enFbcdecMode= FBC_DECODER_MODE_SCAN_LINE;
	//config layer1
	enForeRotate  = V2D_ROT_0;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	//config output
	dither        = V2D_NO_DITHER;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 0x00;
	stDst.w          = 320;
	stDst.h          = 240;
	stDst.stride     = 320*3;
	stDst.format     = V2D_COLOR_FORMAT_RGB888;
	stDstRect.x      = 0;
	stDstRect.y      = 0;
	stDstRect.w      = 320;
	stDstRect.h      = 240;
	//stDst.fbcEncInfo.fd          = out.fd;
	//stDst.fbcEncInfo.offset      = 320*240/16;
	//stDst.fbcEncInfo.bboxLeft    = 0;	
	//stDst.fbcEncInfo.bboxTop     = 0;	
	//stDst.fbcEncInfo.bboxRight   = 319;
	//stDst.fbcEncInfo.bboxBottom  = 239;
	//stDst.fbcEncInfo.enFbcencFmt = FBC_DECODER_FORMAT_RGB888;
	//stDst.fbcEncInfo.is_split    = 1;
	//config blend layer
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = 320;
	stBlendConf.blendlayer[0].blend_area.h = 240;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}
	
	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst, 
								&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}
	
	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
	}
	if (stDst.fbc_enable) {
		readFile(pFbcCase0Header, tmp);
		readFile(pFbcCase0Body, tmp+4800);
	} else {
		readFile(pFbcCase0Raw, tmp);
	}
	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	for (i=0; i<out.size/4; i++) {
		if (*(expect+i) != *(real+i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
			ret = 1;
			break;
		}
	}
	munmap(pLayer0, mapsize0);
	munmap(pDst,    mapsize2);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d blend test case failed!":"v2d blend test case successful!");

	return ret;
}

int v2d_SimpleCase(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stForeGround, stDst;
	V2D_AREA_S stBackGroundRect, stForeGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pDst;
	unsigned int mapsize0, mapsize2;

	V2DLOGD("v2d simple test start\n");
	in.size    = 115200;
	out.size   = 115200;
	mapsize0   = ALIGN_UP(in.size,  PAGESIZE);
	mapsize2   = ALIGN_UP(out.size, PAGESIZE);
	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer0 failed\n");
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}
	ret = readFile(pRawData, pLayer0);
	memset(pDst, 0,  ALIGN_UP(out.size, PAGESIZE));	
	//config layer0
	enBackRotate  = V2D_ROT_0;
	enBackCSCMode = V2D_CSC_MODE_BUTT;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 0;
	stBackGround.fd         = in.fd;
	stBackGround.offset     = 320*240;
	stBackGround.w          = 320;
	stBackGround.h          = 240;
	stBackGround.stride     = 320;
	stBackGround.format     = V2D_COLOR_FORMAT_NV12;
	stBackGroundRect.x      = 0;
	stBackGroundRect.y      = 0;
	stBackGroundRect.w      = 320;
	stBackGroundRect.h      = 240;
	//stBackGround.fbcDecInfo.fd          = in.fd;
	//stBackGround.fbcDecInfo.bboxLeft    = 0;
	//stBackGround.fbcDecInfo.bboxTop     = 0;
	//stBackGround.fbcDecInfo.bboxRight   = 319;
	//stBackGround.fbcDecInfo.bboxBottom  = 239;
	//stBackGround.fbcDecInfo.enFbcdecFmt = FBC_DECODER_FORMAT_NV12;
	//stBackGround.fbcDecInfo.is_split    = 0;
	//stBackGround.fbcDecInfo.enFbcdecMode= FBC_DECODER_MODE_SCAN_LINE;
	//config layer1
	enForeRotate  = V2D_ROT_0;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	//config output
	dither        = V2D_NO_DITHER;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 320*240;
	stDst.w          = 320;
	stDst.h          = 240;
	stDst.stride     = 320;
	stDst.format     = V2D_COLOR_FORMAT_NV12;
	stDstRect.x      = 0;
	stDstRect.y      = 0;
	stDstRect.w      = 320;
	stDstRect.h      = 240;
	//stDst.fbcEncInfo.fd          = out.fd;
	//stDst.fbcEncInfo.offset      = 320*240/16;
	//stDst.fbcEncInfo.bboxLeft    = 0;
	//stDst.fbcEncInfo.bboxTop     = 0;
	//stDst.fbcEncInfo.bboxRight   = 319;
	//stDst.fbcEncInfo.bboxBottom  = 239;
	//stDst.fbcEncInfo.enFbcencFmt = FBC_DECODER_FORMAT_RGB888;
	//stDst.fbcEncInfo.is_split    = 1;
	//config blend layer
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = 320;
	stBlendConf.blendlayer[0].blend_area.h = 240;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}
	
	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst, 
								&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}
	
	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
	}
	if (stDst.fbc_enable) {
		readFile(pFbcCase0Header, tmp);
		readFile(pFbcCase0Body, tmp+4800);
	} else {
		readFile(pRawData, tmp);
	}
	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	for (i=0; i<out.size/4; i++) {
		if (*(expect+i) != *(real+i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
			ret = 1;
			break;
		}
	}
	munmap(pLayer0, mapsize0);
	munmap(pDst,    mapsize2);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d simple test case failed!":"v2d simple test case successful!");
	return ret;
}

int v2d_adv_2layers(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stForeGround, stDst;
	V2D_AREA_S stBackGroundRect, stForeGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, layer1, out;
	void *pLayer0, *pLayer1, *pDst;
	unsigned int mapsize0, mapsize1, mapsize2;

	V2DLOGD("v2d adv0 test start\n");
	in.size     = (128*128*4);
	layer1.size = (128*128*3/2);
	out.size    = (128*128*3/2);
	mapsize0    = ALIGN_UP(in.size,  PAGESIZE);
	mapsize1    = ALIGN_UP(layer1.size,  PAGESIZE);
	mapsize2    = ALIGN_UP(out.size, PAGESIZE);
	printf("map size:%u,%u,%u\n", mapsize0,mapsize1,mapsize2);
	createAllocator();


	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	layer1.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize1, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);

	printf("dmabuf fd:%u, %u,%u\n", in.fd, layer1.fd,out.fd);
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer0 failed\n");
	}
	pLayer1 = mmap(NULL, mapsize1, PROT_READ | PROT_WRITE, MAP_SHARED, layer1.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD(" v2d mmap layer1 failed\n");
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}

	readFile(pNV12Data128, pLayer0);
	readFile(pBGRAData128, pLayer1);

	memset(pDst, 0,  ALIGN_UP(out.size, PAGESIZE));
	//config layer0
	enBackRotate  = V2D_ROT_90;
	enBackCSCMode = V2D_CSC_MODE_RGB_2_BT709NARROW;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));

	stBackGround.fd         = in.fd;
	stBackGround.fbc_enable = 0;
	stBackGround.fbcDecInfo.fd          = 0;

	stBackGround.offset     = 0;
	stBackGround.w          = 128;
	stBackGround.h          = 128;
	stBackGround.stride     = 512;
	stBackGround.format     = V2D_COLOR_FORMAT_BGRA8888;
	stBackGroundRect.x      = 0;
	stBackGroundRect.y      = 0;
	stBackGroundRect.w      = 128;
	stBackGroundRect.h      = 128;

	//config layer1
	enForeRotate  = V2D_ROT_180;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	memset(&stForeGround, 0, sizeof(V2D_SURFACE_S));

	stForeGround.fd         = layer1.fd;
	stForeGround.offset     = 128*128;

	stForeGround.w          = 128;
	stForeGround.h          = 128;
	stForeGround.stride     = 128;
	stForeGround.format     = V2D_COLOR_FORMAT_NV12;
	stForeGroundRect.x      = 0;
	stForeGroundRect.y      = 0;
	stForeGroundRect.w      = 128;
	stForeGroundRect.h      = 128;

	//config output
	dither        = V2D_NO_DITHER;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));

	stDst.fd         = out.fd;
	stDst.offset     = 128*128;

	stDst.w          = 128;
	stDst.h          = 128;
	stDst.stride     = 128;
	stDst.format     = V2D_COLOR_FORMAT_NV12;
	stDstRect.x      = 0;
	stDstRect.y      = 0;
	stDstRect.w      = 128;
	stDstRect.h      = 128;
	//config blend layer
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = 128;
	stBlendConf.blendlayer[0].blend_area.h = 128;
	stBlendConf.blendlayer[1].blend_area.x = 32;
	stBlendConf.blendlayer[1].blend_area.y = 32;
	stBlendConf.blendlayer[1].blend_area.w = 64;
	stBlendConf.blendlayer[1].blend_area.h = 64;
	stBlendConf.blendlayer[1].stBlendFactor.srcAlphaFactor = V2D_BLEND_ONE;
	stBlendConf.blendlayer[1].stBlendFactor.srcColorFactor = V2D_BLEND_SRC_ALPHA;
	stBlendConf.blendlayer[1].stBlendFactor.dstAlphaFactor = V2D_BLEND_ONE_MINUS_SRC_ALPHA;
	stBlendConf.blendlayer[1].stBlendFactor.dstColorFactor = V2D_BLEND_ONE_MINUS_SRC_ALPHA;
	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}

	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, &stForeGround, &stForeGroundRect, NULL, NULL, &stDst,
								&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
	}

	readFile(pNv2LayDst, tmp);

	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	for (i=0; i<out.size/4; i++) {
		if (*(expect+i) != *(real+i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
			ret = 1;
			break;
		}
	}
	munmap(pLayer0, mapsize0);
	munmap(pLayer1, mapsize1);
	munmap(pDst,    mapsize2);
	destroyAllocator();
	V2DLOGD("v2d 2 layer alpha blending %s executed\n", ret ? "unsuccessfully":"successfully");
	return ret;
}

int v2d_PerformanceTest(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stDst;
	V2D_AREA_S stBackGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_ROTATE_ANGLE_E enForeRotate, enBackRotate;
	V2D_CSC_MODE_E enForeCSCMode, enBackCSCMode;
	V2D_DITHER_E dither;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pDst;
	unsigned int mapsize0, mapsize2;

	// 性能测试参数
	const int WIDTH = 4096;
	const int HEIGHT = 2304;
	const int TARGET_FPS = 60;
	const int TEST_DURATION_MS = 1000; // 测试1秒
	const int NV12_SIZE = (WIDTH * HEIGHT * 3) / 2; // NV12格式大小

	struct timespec start_time, end_time;
	long long total_time_ns = 0;
	int frame_count = 0;
	double actual_fps = 0.0;

	V2DLOGD("v2d 4K60FPS performance test start\n");
	
	// 分配缓冲区
	in.size = NV12_SIZE;
	out.size = NV12_SIZE;
	mapsize0 = ALIGN_UP(in.size, PAGESIZE);
	mapsize2 = ALIGN_UP(out.size, PAGESIZE);
	
	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD("v2d mmap layer0 failed\n");
		return -1;
	}
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD("v2d mmap dst failed\n");
		munmap(pLayer0, mapsize0);
		return -1;
	}

	// 初始化测试数据（可以用测试图案或真实视频数据）
	// 这里简单初始化为测试数据
	memset(pLayer0, 0x80, mapsize0); // Y分量填充128
	memset(pDst, 0, ALIGN_UP(out.size, PAGESIZE));

	// 配置输入层 (3840x2160 NV12)
	enBackRotate = V2D_ROT_0;
	enBackCSCMode = V2D_CSC_MODE_BUTT;
	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 0;
	stBackGround.fd = in.fd;
	stBackGround.offset = WIDTH * HEIGHT; // NV12 UV偏移
	stBackGround.w = WIDTH;
	stBackGround.h = HEIGHT;
	stBackGround.stride = WIDTH;
	stBackGround.format = V2D_COLOR_FORMAT_NV12;
	stBackGroundRect.x = 0;
	stBackGroundRect.y = 0;
	stBackGroundRect.w = WIDTH;
	stBackGroundRect.h = HEIGHT;

	// 配置输出层
	enForeRotate = V2D_ROT_0;
	enForeCSCMode = V2D_CSC_MODE_BUTT;
	dither = V2D_NO_DITHER;
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd = out.fd;
	stDst.offset = WIDTH * HEIGHT;
	stDst.w = WIDTH;
	stDst.h = HEIGHT;
	stDst.stride = WIDTH;
	stDst.format = V2D_COLOR_FORMAT_NV12;
	stDstRect.x = 0;
	stDstRect.y = 0;
	stDstRect.w = WIDTH;
	stDstRect.h = HEIGHT;

	// 配置混合层
	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = WIDTH;
	stBlendConf.blendlayer[0].blend_area.h = HEIGHT;

	V2DLOGD("Starting performance test: %dx%d @ %d FPS target\n", WIDTH, HEIGHT, TARGET_FPS);

	// 预热运行几次，让系统进入稳定状态
	for (int i = 0; i < 5; i++) {
		ret = V2D_BeginJob(&hHandle);
		if (ret) {
			V2DLOGD("V2D_BeginJob err in warmup\n");
			goto cleanup;
		}
		
		ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst, 
									&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
		if (ret) {
			V2DLOGD("V2D_AddBlendTask err in warmup\n");
			V2D_EndJob(hHandle);
			goto cleanup;
		}
		
		ret = V2D_EndJob(hHandle);
		if (ret) {
			V2DLOGD("V2D_EndJob err in warmup\n");
			goto cleanup;
		}
	}

	// 开始性能测试
	clock_gettime(CLOCK_MONOTONIC, &start_time);

	while (total_time_ns < TEST_DURATION_MS * 1000000LL) {
		struct timespec frame_start, frame_end;
		
		clock_gettime(CLOCK_MONOTONIC, &frame_start);
		
		// 处理一帧
		ret = V2D_BeginJob(&hHandle);
		if (ret) {
			V2DLOGD("V2D_BeginJob err at frame %d\n", frame_count);
			break;
		}
		
		ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, NULL, NULL, &stDst, 
									&stDstRect, &stBlendConf, enForeRotate, enBackRotate, enForeCSCMode, enBackCSCMode, NULL, dither);
		if (ret) {
			V2DLOGD("V2D_AddBlendTask err at frame %d\n", frame_count);
			V2D_EndJob(hHandle);
			break;
		}
		
		ret = V2D_EndJob(hHandle);
		if (ret) {
			V2DLOGD("V2D_EndJob err at frame %d\n", frame_count);
			break;
		}
		
		clock_gettime(CLOCK_MONOTONIC, &frame_end);
		
		// 计算帧处理时间
		long long frame_time_ns = (frame_end.tv_sec - frame_start.tv_sec) * 1000000000LL + 
								 (frame_end.tv_nsec - frame_start.tv_nsec);
		
		frame_count++;
		total_time_ns += frame_time_ns;
		
		// 每处理10帧输出一次进度
		if (frame_count % 10 == 0) {
			double current_fps = (double)frame_count / (total_time_ns / 1000000000.0);
			V2DLOGD("Processed %d frames, current FPS: %.2f\n", frame_count, current_fps);
		}
		
		// 如果单帧处理时间超过目标帧时间，可能无法达到目标FPS
		long long target_frame_time_ns = 1000000000LL / TARGET_FPS;
		if (frame_time_ns > target_frame_time_ns) {
			V2DLOGD("Warning: Frame %d processing time %.2fms exceeds target %.2fms\n", 
					frame_count, frame_time_ns / 1000000.0, target_frame_time_ns / 1000000.0);
		}
	}

	clock_gettime(CLOCK_MONOTONIC, &end_time);
	
	long long total_test_time_ns = (end_time.tv_sec - start_time.tv_sec) * 1000000000LL + 
								  (end_time.tv_nsec - start_time.tv_nsec);
	
	actual_fps = (double)frame_count / (total_test_time_ns / 1000000000.0);
	double avg_frame_time_ms = total_test_time_ns / (frame_count * 1000000.0);

	V2DLOGD("=== Performance Test Results ===\n");
	V2DLOGD("Resolution: %dx%d\n", WIDTH, HEIGHT);
	V2DLOGD("Total frames processed: %d\n", frame_count);
	V2DLOGD("Total test time: %.2f ms\n", total_test_time_ns / 1000000.0);
	V2DLOGD("Average frame time: %.2f ms\n", avg_frame_time_ms);
	V2DLOGD("Actual FPS: %.2f\n", actual_fps);
	V2DLOGD("Target FPS: %d\n", TARGET_FPS);
	V2DLOGD("Performance: %.1f%% of target\n", (actual_fps / TARGET_FPS) * 100.0);

	if (actual_fps >= TARGET_FPS) {
		V2DLOGD("✓ SUCCESS: Achieved target performance of %d FPS\n", TARGET_FPS);
		ret = 0;
	} else {
		V2DLOGD("✗ FAILED: Did not achieve target performance of %d FPS\n", TARGET_FPS);
		ret = 1;
	}

cleanup:
	munmap(pLayer0, mapsize0);
	munmap(pDst, mapsize2);
	destroyAllocator();
	
	return ret;
}

int v2d_yuv2rgb_test_common(const v2d_test_config_t *config)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stBackGround, stDst;
	V2D_AREA_S stBackGroundRect, stDstRect;
	V2D_BLEND_CONF_S stBlendConf;
	V2D_DITHER_E dither = V2D_NO_DITHER;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;
	bool cpu_access_need = true;

	struct v2d_alloc_dma_buf in, out;
	void *pLayer0, *pDst;
	unsigned int mapsize0, mapsize2;

	V2DLOGD("v2d %s test start\n", config->test_name);
	
	int src_pixel_size = get_pixel_size(config->src_format);
	int dst_pixel_size = get_pixel_size(config->dst_format);
	
	in.size = (config->width * config->height * src_pixel_size) / 
		(config->src_format == V2D_COLOR_FORMAT_NV12 ? 2 : 1);
	out.size = config->dst_width * config->dst_height * dst_pixel_size;
	
	mapsize0 = ALIGN_UP(in.size, PAGESIZE);
	mapsize2 = ALIGN_UP(out.size, PAGESIZE);

	createAllocator();
	in.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize2, 0, 0);
	printf("dmabuf fd:%u, %u\n", in.fd, out.fd);
	
	pLayer0 = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	if (pLayer0 == MAP_FAILED) {
		V2DLOGD("v2d mmap layer0 failed\n");
		ret = -1;
		goto cleanup;
	}
	
	pDst = mmap(NULL, mapsize2, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD("v2d mmap dst failed\n");
		ret = -1;
		goto cleanup;
	}

	ret = readFile(config->input_file, pLayer0);
	if (ret) {
		V2DLOGD("readFile %s failed\n", config->input_file);
		goto cleanup;
	}
	
	memset(pDst, 0, ALIGN_UP(out.size, PAGESIZE));

	memset(&stBackGround, 0, sizeof(V2D_SURFACE_S));
	stBackGround.fbc_enable = 0;
	stBackGround.fd = in.fd;
	stBackGround.offset = (config->src_format == V2D_COLOR_FORMAT_NV12) ? 
				(config->width * config->height) : 0;
	stBackGround.w = config->width;
	stBackGround.h = config->height;
	stBackGround.stride = config->width;
	stBackGround.format = config->src_format;
	stBackGroundRect.x = 0;
	stBackGroundRect.y = 0;
	stBackGroundRect.w = config->width;
	stBackGroundRect.h = config->height;

	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd = out.fd;
	stDst.offset = 0x00;
	stDst.w = config->dst_width;
	stDst.h = config->dst_height;
	stDst.stride = config->dst_width * dst_pixel_size;
	stDst.format = config->dst_format;
	stDstRect.x = 0;
	stDstRect.y = 0;
	stDstRect.w = config->dst_width;
	stDstRect.h = config->dst_height;

	memset(&stBlendConf, 0, sizeof(V2D_BLEND_CONF_S));
	stBlendConf.blendlayer[0].blend_area.x = 0;
	stBlendConf.blendlayer[0].blend_area.y = 0;
	stBlendConf.blendlayer[0].blend_area.w = config->dst_width;
	stBlendConf.blendlayer[0].blend_area.h = config->dst_height;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		goto cleanup;
	}

	ret = V2D_AddBlendTask(hHandle, &stBackGround, &stBackGroundRect, NULL, NULL, 
				NULL, NULL, &stDst, &stDstRect, &stBlendConf, 
				config->rotate, config->rotate, V2D_CSC_MODE_BUTT, 
				config->csc_mode, NULL, dither);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		V2D_EndJob(hHandle);
		goto cleanup;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		goto cleanup;
	}

	tmp = malloc(out.size);
	if (!tmp) {
		V2DLOGD("malloc fail\n");
		ret = -1;
		goto cleanup;
	}

	// ret = writeFile((char*)config->output_file, out.size, pDst);
	// if (ret != 0) {
	// 	V2DLOGD("Failed to save result file: %s\n", config->output_file);
	// } else {
	// 	V2DLOGD("Result saved to %s, size: %d bytes\n", config->output_file, out.size);
	// }

	readFile(config->output_file, tmp);
	real = (unsigned int *)tmp;
	expect = (unsigned int *)pDst;
	
	for (i = 0; i < out.size / 4; i++) {
		if (*(expect + i) != *(real + i)) {
			V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n", i, *(expect + i), *(real + i));
			ret = 1;
			break;
		}
	}

	cleanup:
	if (tmp) free(tmp);
	if (pLayer0 != MAP_FAILED) munmap(pLayer0, mapsize0);
	if (pDst != MAP_FAILED) munmap(pDst, mapsize2);
	destroyAllocator();
	
	V2DLOGD("%s\n", ret ? 
		"v2d test case failed!" : "v2d test case successful!");
	return ret;
}

int v2d_yuv2rgb90_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_90,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1080,
		.dst_height = 1920,
		.input_file = pNV12Data,
		.output_file = pBGRA8888Data90,
		.test_name = "yuv2rgb90"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgb270_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_270,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1080,
		.dst_height = 1920,
		.input_file = pNV12Data,
		.output_file = pBGRA8888Data270,
		.test_name = "yuv2rgb270"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgbfilp_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_FLIP,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pBGRA8888DataFlip,
		.test_name = "yuv2rgbfilp"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgb180_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_180,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pBGRA8888Data180,
		.test_name = "yuv2rgb180"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgbmirror_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_MIRROR,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pBGRA8888DataMirror,
		.test_name = "yuv2rgbmirror"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgb565_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_RGB565,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pRGB565Data,
		.test_name = "yuv2rgb565"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2rgb888_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_RGB888,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pRGB888Data,
		.test_name = "yuv2rgb888"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_yuv2argb8888_test(void)
{
	v2d_test_config_t config = {
		.width = 1920,
		.height = 1080,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_ARGB8888,
		.dst_width = 1920,
		.dst_height = 1080,
		.input_file = pNV12Data,
		.output_file = pARGB8888Data,
		.test_name = "yuv2argb8888"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_BigInputOutputCase(void)
{
	v2d_test_config_t config = {
		.width = 4096,
		.height = 2304,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 4096,
		.dst_height = 2304,
		.input_file = pNV12Data4096,
		.output_file = pBGRAData4096,
		.test_name = "4Kto4K"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_ScaleUp8Case(void)
{
	v2d_test_config_t config = {
		.width = 128,
		.height = 128,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 1024,
		.dst_height = 1024,
		.input_file = pNV12Data128,
		.output_file = pBGRAData1024,
		.test_name = "scaleup8"
	};
	return v2d_yuv2rgb_test_common(&config);
}

int v2d_ScaleDown8Case(void)
{
	v2d_test_config_t config = {
		.width = 1024,
		.height = 1024,
		.rotate = V2D_ROT_0,
		.csc_mode = V2D_CSC_MODE_BT709NARROW_2_RGB,
		.src_format = V2D_COLOR_FORMAT_NV12,
		.dst_format = V2D_COLOR_FORMAT_BGRA8888,
		.dst_width = 128,
		.dst_height = 128,
		.input_file = pNV12Data1024,
		.output_file = pBGRAData128,
		.test_name = "scaledown8"
	};
	return v2d_yuv2rgb_test_common(&config);
}

//fill test
int v2d_fill_test(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stDst;
	V2D_AREA_S stDstRect;
	V2D_FILLCOLOR_S stFillColor;

	struct v2d_alloc_dma_buf out;
	void *pDst;
	unsigned int mapsize;
	bool cpu_access_need = true;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;

	V2DLOGD("v2d fill test start\n");
	out.size   = 320*240*4;
	mapsize   = ALIGN_UP(out.size, PAGESIZE);
	createAllocator();
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize, 0, 0);
	pDst = mmap(NULL, mapsize, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	if (pDst == MAP_FAILED) {
		V2DLOGD(" v2d mmap dst failed\n");
	}
	//set background grey
	memset(pDst, 0x80,  mapsize);
	//config FillColor
	stFillColor.format = V2D_COLOR_FORMAT_RGBA8888;
	stFillColor.colorvalue  = 0x00ffcc66;
	//config output
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 0x00;
	stDst.w          = 320;
	stDst.h          = 240;
	stDst.stride     = 320*4;
	stDst.format     = V2D_COLOR_FORMAT_RGBA8888;
	//output crop x,y must align 16
	stDstRect.x      = 32;
	stDstRect.y      = 32;
	stDstRect.w      = 210;
	stDstRect.h      = 180;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}
	ret = V2D_AddFillTask(hHandle, &stDst, &stDstRect,  &stFillColor);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	if (ret) {
		goto fini;
	}
	//compare
	// tmp = malloc(out.size);
	// if (!tmp) {
	// 	V2DLOGD("malloc fail\n");
	// }
	// readFile("fill_rgba8888.dump", tmp);
	// expect = (unsigned int *)tmp;
	// real   = (unsigned int *)pDst;
	// for (i=0; i<out.size/4; i++) {
	// 	if (*(expect+i) != *(real+i)) {
	// 		V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
	// 		ret = 1;
	// 		break;
	// 	}
	// }
fini:
	munmap(pDst, mapsize);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d fill test case failed!":"v2d fill test case successful!");
	return ret;
}
//blit test
int v2d_blit_test(void)
{
	int ret = 0;
	V2D_HANDLE hHandle;
	V2D_SURFACE_S stSrc, stDst;
	V2D_AREA_S stSrcRect, stDstRect;
	struct v2d_alloc_dma_buf in, out;
	unsigned int mapsize0, mapsize1;
	void *pSrc, *pDst;
	bool cpu_access_need = true;
	void *tmp = NULL;
	int i;
	unsigned int *real, *expect;

	V2DLOGD("v2d blit test start\n");
	in.size  = 320*240*4;
	out.size = 320*240*4;
	mapsize0 = ALIGN_UP(out.size, PAGESIZE);
	mapsize1 = mapsize0;
	createAllocator();
	in.fd  = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize0, 0, 0);
	out.fd = DmabufHeapAllocSystem(bufferAllocator, cpu_access_need, mapsize1, 0, 0);
	pSrc = mmap(NULL, mapsize0, PROT_READ | PROT_WRITE, MAP_SHARED, in.fd, 0);
	pDst = mmap(NULL, mapsize1, PROT_READ | PROT_WRITE, MAP_SHARED, out.fd, 0);
	//read input
	// ret = readFile("adv_320_240_rgba8888.raw", pSrc);
	//set background grey
	memset(pDst, 0x80,  mapsize1);
	//config layer0
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stSrc.fbc_enable = 0;
	stSrc.fd         = in.fd;
	stSrc.offset     = 0x00;
	stSrc.w          = 320;
	stSrc.h          = 240;
	stSrc.stride     = 320*4;
	stSrc.format     = V2D_COLOR_FORMAT_RGBA8888;
	stSrcRect.x      = 53;
	stSrcRect.y      = 37;
	stSrcRect.w      = 200;
	stSrcRect.h      = 180;
	//config output
	memset(&stDst, 0, sizeof(V2D_SURFACE_S));
	stDst.fbc_enable = 0;
	stDst.fd         = out.fd;
	stDst.offset     = 0x00;
	stDst.w          = 320;
	stDst.h          = 240;
	stDst.stride     = 320*4;
	stDst.format     = V2D_COLOR_FORMAT_RGBA8888;
	//output crop x,y must align 16
	stDstRect.x      = 64;
	stDstRect.y      = 32;
	stDstRect.w      = 200;
	stDstRect.h      = 180;

	ret = V2D_BeginJob(&hHandle);
	if (ret) {
		V2DLOGD("V2D_BeginJob err\n");
		return ret;
	}
	ret = V2D_AddBitblitTask(hHandle, &stDst, &stDstRect, &stSrc, &stSrcRect, V2D_CSC_MODE_BUTT);
	if (ret) {
		V2DLOGD("V2D_AddBlendTask err\n");
		return ret;
	}

	ret = V2D_EndJob(hHandle);
	if (ret) {
		V2DLOGD("V2D_EndJob err\n");
		return ret;
	}
	if (ret) {
		goto fini;
	}
	//compare
	// tmp = malloc(out.size);
	// if (!tmp) {
	// 	V2DLOGD("malloc fail\n");
	// }
	// readFile("blit_rgba8888.dump", tmp);
	// expect = (unsigned int *)tmp;
	// real   = (unsigned int *)pDst;
	// for (i=0; i<out.size/4; i++) {
	// 	if (*(expect+i) != *(real+i)) {
	// 		V2DLOGD("i:%d,exp:0x%08x,real:0x%08x\n",i,*(expect+i),*(real+i));
	// 		ret = 1;
	// 		break;
	// 	}
	// }
fini:
	munmap(pSrc, mapsize0);
	munmap(pDst, mapsize1);
	destroyAllocator();
	V2DLOGD("%s\n", ret ? "v2d blit test case failed!":"v2d blit test case successful!");
	return ret;
}
int main(int argc, char** argv)
{
	int ret = 0;

	if (argc < 2) {
		printf("spacemit v2d test cases:\n");
		printf("  --rate 200M          set rate to 200M\n");
		printf("  --rate 300M          set rate to 300M\n");
		printf("  --rate 400M          set rate to 400M\n");
		printf("  --rate 500M          set rate to 500M\n");
		printf("  --fill               fill test case\n");
		printf("  --blit               blit test case\n");
		printf("  --blend              blend test case\n");
		printf("  --yuv2rgb            yuv2rgb test case\n");
		printf("  --dither             yuv2rgb dither test\n");
		printf("  --yuv2rgb90          yuv2rgb rotate 90\n");
		printf("  --yuv2rgb180         yuv2rgb rotate 180\n");
		printf("  --yuv2rgb270         yuv2rgb rotate 270\n");
		printf("  --yuv2rgbflip        yuv2rgb flip\n");
		printf("  --yuv2rgbmirror      yuv2rgb mirror\n");
		printf("  --yuv2rgb565         yuv2rgb rgb565\n");
		printf("  --yuv2rgb888         yuv2rgb rgb888\n");
		printf("  --yuv2argb8888       yuv2argb8888\n");
		printf("  --4kto4k             4k input/output\n");
		printf("  --scaleup8           scale up x8\n");
		printf("  --scaledown8         scale down x8\n");
		printf("  --performance        performance test\n");
		printf("  --2layers            advanced 2 layers\n");
		printf("  --help               show this help\n");
	}

	if ((argc == 3) && (strcmp(argv[1], "--rate")  == 0) && (strcmp(argv[2], "200M")  == 0)) {
		write_sysfile(sysfile, "204800000");
		ret = v2d_SimpleCase();
	} else if ((argc == 3) && (strcmp(argv[1], "--rate")  == 0) && (strcmp(argv[2], "300M")  == 0)) {
		write_sysfile(sysfile, "307200000");
		ret = v2d_SimpleCase();
	} else if ((argc == 3) && (strcmp(argv[1], "--rate")  == 0) && (strcmp(argv[2], "400M")  == 0)) {
		write_sysfile(sysfile, "409600000");
		ret = v2d_SimpleCase();
	} else if ((argc == 3) && (strcmp(argv[1], "--rate")  == 0) && (strcmp(argv[2], "500M")  == 0)) {
		write_sysfile(sysfile, "491520000");
		ret = v2d_SimpleCase();
	} else if (strcmp(argv[1], "--fill") == 0) {
		ret = ret = v2d_fill_test();
	} else if (strcmp(argv[1], "--blit") == 0) {
		ret = v2d_blit_test();
	} else if (strcmp(argv[1], "--blend") == 0) {
		ret = v2d_adv();
	} else if (strcmp(argv[1], "--yuv2rgb") == 0) {
		ret = v2d_yuv2rgb_test();
	} else if (strcmp(argv[1], "--dither") == 0) {
		ret = v2d_yuv2rgb_dither_test();
	} else if (strcmp(argv[1], "--yuv2rgb90") == 0) {
		ret = v2d_yuv2rgb90_test();
	} else if (strcmp(argv[1], "--yuv2rgb180") == 0) {
		ret = v2d_yuv2rgb180_test();
	} else if (strcmp(argv[1], "--yuv2rgb270") == 0) {
		ret = v2d_yuv2rgb270_test();
	} else if (strcmp(argv[1], "--yuv2rgbflip") == 0) {
		ret = v2d_yuv2rgbfilp_test();
	} else if (strcmp(argv[1], "--yuv2rgbmirror") == 0) {
		ret = v2d_yuv2rgbmirror_test();
	} else if (strcmp(argv[1], "--4kto4k") == 0) {
		ret = v2d_BigInputOutputCase();
	} else if (strcmp(argv[1], "--scaleup8") == 0) {
		ret = v2d_ScaleUp8Case();
	} else if (strcmp(argv[1], "--scaledown8") == 0) {
		ret = v2d_ScaleDown8Case();
	} else if (strcmp(argv[1], "--yuv2rgb565") == 0) {
		ret = v2d_yuv2rgb565_test();
	} else if (strcmp(argv[1], "--yuv2rgb888") == 0) {
		ret = v2d_yuv2rgb888_test();
	} else if (strcmp(argv[1], "--yuv2argb8888") == 0) {
		ret = v2d_yuv2argb8888_test();
	} else if (strcmp(argv[1], "--performance") == 0) {
		ret = v2d_PerformanceTest();
	} else if (strcmp(argv[1], "--2layers") == 0) {
		ret = v2d_adv_2layers();
	} else if (strcmp(argv[1], "--help") == 0) {
		printf("spacemit v2d test cases:\n");
		printf("Usage:\n");
		printf("  v2d_test [options]\n\n");

		printf("Rate options:\n");
		printf("  --rate 200M            set v2d rate to 200M\n");
		printf("  --rate 300M            set v2d rate to 300M\n");
		printf("  --rate 400M            set v2d rate to 400M\n");
		printf("  --rate 500M            set v2d rate to 500M\n\n");

		printf("Basic test cases:\n");
		printf("  --fill                 fill test case\n");
		printf("  --blit                 blit test case\n");
		printf("  --blend                blend test case\n");
		printf("  --yuv2rgb              yuv to rgb test case\n");
		printf("  --dither               yuv to rgb dither test\n\n");

		printf("Transform test cases:\n");
		printf("  --yuv2rgb90            yuv to rgb rotate 90\n");
		printf("  --yuv2rgb180           yuv to rgb rotate 180\n");
		printf("  --yuv2rgb270           yuv to rgb rotate 270\n");
		printf("  --yuv2rgbflip          yuv to rgb flip\n");
		printf("  --yuv2rgbmirror        yuv to rgb mirror\n\n");

		printf("Format test cases:\n");
		printf("  --yuv2rgb565           yuv to rgb565\n");
		printf("  --yuv2rgb888           yuv to rgb888\n");
		printf("  --yuv2argb8888         yuv to argb8888\n\n");

		printf("Scale & stress test cases:\n");
		printf("  --4kto4k               4K input to 4K output\n");
		printf("  --scaleup8             scale up x8\n");
		printf("  --scaledown8           scale down x8\n");
		printf("  --2layers              advanced 2 layers\n");
		printf("  --performance          performance test\n\n");
	} else {
		printf("spacemit v2d test case, intput error!\n");
	}

	return ret;
}
