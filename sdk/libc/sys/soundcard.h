#pragma once
/* For /dev/audio and /dev/microphone: 48,000 frames per second, 16 bit, two channels. Of the calls other systems have for their
 * /dev/dsp there is the first one. */
#include <sys/ioctl.h>
#define SNDCTL_DSP_GETODELAY 0x80045017ul   /* int *: bytes that were written and are not played yet */
#define SNDCTL_MICROPHONE_INFO 0x80385801ul /* struct microphone_info *, with /dev/microphone; asking does not switch it on */
struct microphone_info { unsigned present, recording; char name[48]; }; /* recording: some program is listening */
