#ifndef RM_CORE_AI_H
#define RM_CORE_AI_H

#include "types.h"
#include "physics.h"

void rm_ai_compute_control(const RmSession *session,
                           uint8_t rider_idx,
                           RmRiderControl *out_ctrl);

#endif /* RM_CORE_AI_H */
