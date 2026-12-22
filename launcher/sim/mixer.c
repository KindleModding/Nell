#include <jni.h>
#define L(n) jobject Java_com_lab126_sound_mixer_Mixer_##n(JNIEnv*e,jobject o){ return (*e)->AllocObject(e,(*e)->FindClass(e,"com/lab126/sound/mixer/MixerLevel")); }
L(mixerGetBassLevel) L(mixerGetTrebleLevel) L(mixerGetHeadphoneVolumeLevel) L(mixerGetSpeakerVolumeLevel)
#define Z(n) jint Java_com_lab126_sound_mixer_Mixer_##n(void){return 0;}
Z(close) Z(isEnabled) Z(isHeadphoneInserted) Z(mixerEnable) Z(mixerMergeLeftRightChannels) Z(mixerOpen) Z(mixerSetBassLevel) Z(mixerSetTrebleLevel) Z(mixerSetHeadphoneVolumeLevel) Z(mixerSetSpeakerVolumeLevel)
