#ifndef RM_MD_AUDIO_H
#define RM_MD_AUDIO_H

#include "../../core/hal.h"

void md_audio_init(void);
void md_audio_step(const RmAudioState *audio);

#endif /* RM_MD_AUDIO_H */
