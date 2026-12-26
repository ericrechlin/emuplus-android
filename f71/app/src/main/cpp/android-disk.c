// SPDX-License-Identifier: GPL-2.0-or-later

#include <jni.h>
// The drive lock and slots are private to this translation unit. Keep the shared core unchanged.
#include "core/hpildisk.c"

// Export the sectors the calculator sees, including writes still in the journal.
// Release the drive before calling a storage provider, which may take an arbitrary time.
JNIEXPORT jbyteArray JNICALL Java_org_emulator_calculator_LargeScreen_driveImage(JNIEnv *env, jclass cls, jint drive)
{
    jbyteArray copy = NULL;
    IMGFILE *image;

    if (!bDiskInit || drive < 1 || drive > HPIL_DISK_DRIVES) return NULL;
    EnterCriticalSection(&csDisk);
    image = aSlots[drive - 1].pImg;
    if (image != NULL)
    {
        jsize size = (jsize) (ImgFileSectors(image) * LIF_SECTOR); // at most 16 MB
        copy = (*env)->NewByteArray(env, size);
        if (copy != NULL)
            (*env)->SetByteArrayRegion(env, copy, 0, size, (const jbyte *) ImgFileData(image));
    }
    LeaveCriticalSection(&csDisk);
    return copy;
}
