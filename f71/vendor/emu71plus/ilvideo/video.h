/* Portable ILVideo80 device interface. GPL-2.0-or-later. */
#ifndef EMU71_ILVIDEO_H
#define EMU71_ILVIDEO_H

#include <stdint.h>
#include "../TERMINAL.H"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IlVideo IlVideo;

IlVideo *IlVideoCreate(int cols, int rows);
void IlVideoDestroy(IlVideo *video);
void IlVideoResize(IlVideo *video, int cols, int rows);
void IlVideoResetAddress(IlVideo *video);
uint16_t IlVideoFrame(IlVideo *video, uint16_t frame, int *listened);
Terminal *IlVideoScreen(IlVideo *video);

#ifdef __cplusplus
}
#endif
#endif
