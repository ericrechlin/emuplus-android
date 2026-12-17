#pragma once
/* Host stand-in for the OpenSL ES types and calls used by win32-layer.c.
   slCreateEngine fails, so the host build runs without sound. */
#include <stdint.h>
typedef uint32_t SLuint32;
typedef int32_t SLint32;
typedef int16_t SLint16;
typedef uint16_t SLuint16;
typedef SLuint32 SLresult;
typedef SLuint32 SLboolean;
typedef const struct SLInterfaceID_ *SLInterfaceID;
#define SL_BOOLEAN_FALSE ((SLboolean) 0)
#define SL_BOOLEAN_TRUE ((SLboolean) 1)
#define SL_RESULT_SUCCESS ((SLresult) 0)
#define SL_RESULT_BUFFER_INSUFFICIENT ((SLresult) 7)
#define SL_RESULT_FEATURE_UNSUPPORTED ((SLresult) 12)
#define SL_DATALOCATOR_OUTPUTMIX ((SLuint32) 4)
#define SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE ((SLuint32) 0x800007BD)
#define SL_DATAFORMAT_PCM ((SLuint32) 2)
#define SL_SAMPLINGRATE_8 ((SLuint32) 8000000)
#define SL_SAMPLINGRATE_11_025 ((SLuint32) 11025000)
#define SL_SAMPLINGRATE_16 ((SLuint32) 16000000)
#define SL_SAMPLINGRATE_22_05 ((SLuint32) 22050000)
#define SL_SAMPLINGRATE_44_1 ((SLuint32) 44100000)
#define SL_SAMPLINGRATE_48 ((SLuint32) 48000000)
#define SL_PCMSAMPLEFORMAT_FIXED_8 ((SLuint16) 8)
#define SL_PCMSAMPLEFORMAT_FIXED_16 ((SLuint16) 16)
#define SL_SPEAKER_FRONT_LEFT ((SLuint32) 1)
#define SL_SPEAKER_FRONT_RIGHT ((SLuint32) 2)
#define SL_SPEAKER_FRONT_CENTER ((SLuint32) 4)
#define SL_BYTEORDER_LITTLEENDIAN ((SLuint32) 2)
#define SL_PLAYSTATE_STOPPED ((SLuint32) 1)
#define SL_PLAYSTATE_PAUSED ((SLuint32) 2)
#define SL_PLAYSTATE_PLAYING ((SLuint32) 3)
#define SL_IID_ENGINE ((SLInterfaceID) 0)
#define SL_IID_ENVIRONMENTALREVERB ((SLInterfaceID) 0)
#define SL_IID_BUFFERQUEUE ((SLInterfaceID) 0)
#define SL_IID_EFFECTSEND ((SLInterfaceID) 0)
#define SL_IID_MUTESOLO ((SLInterfaceID) 0)
#define SL_IID_PLAY ((SLInterfaceID) 0)
#define SL_IID_VOLUME ((SLInterfaceID) 0)

typedef struct { SLuint32 locatorType; void *outputMix; } SLDataLocator_OutputMix;
typedef struct {
    SLuint32 formatType, numChannels, samplesPerSec, bitsPerSample, containerSize, channelMask, endianness;
} SLDataFormat_PCM;
typedef struct { void *pLocator; void *pFormat; } SLDataSource;
typedef struct { void *pLocator; void *pFormat; } SLDataSink;
typedef struct SLEngineOption_ { SLuint32 feature, data; } SLEngineOption;

struct SLObjectItf_;
typedef const struct SLObjectItf_ *const *SLObjectItf;
struct SLObjectItf_ {
    SLresult (*Realize)(SLObjectItf self, SLboolean async);
    SLresult (*GetInterface)(SLObjectItf self, const SLInterfaceID iid, void *pInterface);
    void (*Destroy)(SLObjectItf self);
};
struct SLEngineItf_;
typedef const struct SLEngineItf_ *const *SLEngineItf;
struct SLEngineItf_ {
    SLresult (*CreateAudioPlayer)(SLEngineItf self, SLObjectItf *pPlayer, SLDataSource *pAudioSrc, SLDataSink *pAudioSnk,
                                  SLuint32 numInterfaces, const SLInterfaceID *pInterfaceIds, const SLboolean *pInterfaceRequired);
    SLresult (*CreateOutputMix)(SLEngineItf self, SLObjectItf *pMix, SLuint32 numInterfaces,
                                const SLInterfaceID *pInterfaceIds, const SLboolean *pInterfaceRequired);
};
struct SLPlayItf_;
typedef const struct SLPlayItf_ *const *SLPlayItf;
struct SLPlayItf_ { SLresult (*SetPlayState)(SLPlayItf self, SLuint32 state); };
typedef const void *const *SLVolumeItf;
typedef const void *const *SLEffectSendItf;
typedef const void *const *SLMuteSoloItf;
typedef const void *const *SLEnvironmentalReverbItf;

static inline SLresult slCreateEngine(SLObjectItf *pEngine, SLuint32 numOptions, const SLEngineOption *pEngineOptions,
                                      SLuint32 numInterfaces, const SLInterfaceID *pInterfaceIds,
                                      const SLboolean *pInterfaceRequired) {
    (void) numOptions; (void) pEngineOptions; (void) numInterfaces; (void) pInterfaceIds; (void) pInterfaceRequired;
    if (pEngine) *pEngine = 0;
    return SL_RESULT_FEATURE_UNSUPPORTED;
}
