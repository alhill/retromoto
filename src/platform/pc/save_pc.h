#ifndef RM_PC_SAVE_H
#define RM_PC_SAVE_H

#include "../../core/types.h"
#include <stdbool.h>

bool rm_pc_save_exists(bool is_career);
bool rm_pc_save_write(bool is_career, const RmSaveData *data);
bool rm_pc_save_read(bool is_career, RmSaveData *out_data);
void rm_pc_save_delete(bool is_career);

bool rm_pc_records_write(const RmRecordsSaveData *data);
bool rm_pc_records_read(RmRecordsSaveData *out_data);

#endif /* RM_PC_SAVE_H */
