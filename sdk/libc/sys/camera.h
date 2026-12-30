#pragma once
/* Cameras: /dev/camera0 to /dev/camera3. Open one, choose one of its modes with camera_start(), then every camera_picture() brings the next picture; poll() tells when there
 * is one. The camera is on until everybody has closed it. All of them return -1 and set errno. */
#ifdef __cplusplus
extern "C" {
#endif
#define CAMERA_MOST 4
enum { CAMERA_FORMAT_JPEG = 1, CAMERA_FORMAT_YUY2, CAMERA_FORMAT_NV12 }; /* a JPEG picture can come without its Huffman tables: those of the standard are meant */
struct camera_info { unsigned present, running, modes, reserved; char name[64], id[32]; }; /* running: some program is looking; id: the same as long as it stays in its socket */
struct camera_mode { unsigned format; unsigned short width, height; unsigned interval; }; /* interval: between two pictures, in 100 ns */
struct camera_picture { void *data; unsigned room, length; unsigned long when; unsigned number, reserved; }; /* data, room: where it shall go; when: CLOCK_MONOTONIC, in ns; number: also counts pictures that were missed */
int camera_getinfo(int number, struct camera_info *info);
int camera_getmodes(int number, struct camera_mode *modes, int room); /* returns how many it has */
int camera_start(int fd, const struct camera_mode *mode); /* EBUSY: another program uses it with another mode; ENOSPC: too much is going on at this USB controller */
int camera_picture(int fd, struct camera_picture *picture); /* EMSGSIZE: `length` says how much room it needs; EAGAIN: with O_NONBLOCK, there is no new one; ENODEV: it has been pulled out */
#ifdef __cplusplus
}
#endif
