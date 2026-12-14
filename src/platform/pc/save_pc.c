#include "save_pc.h"
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

static const char *save_path(bool is_career) {
    return is_career ? "saves/career.sav" : "saves/championship.sav";
}

bool rm_pc_save_exists(bool is_career) {
    FILE *fp = fopen(save_path(is_career), "rb");
    if (!fp) return false;
    fclose(fp);
    return true;
}

bool rm_pc_save_write(bool is_career, const RmSaveData *data) {
    if (!data) return false;
    mkdir("saves", 0755);
    FILE *fp = fopen(save_path(is_career), "wb");
    if (!fp) return false;
    size_t n = fwrite(data, sizeof(*data), 1u, fp);
    fclose(fp);
    return n == 1u;
}

bool rm_pc_save_read(bool is_career, RmSaveData *out_data) {
    if (!out_data) return false;
    FILE *fp = fopen(save_path(is_career), "rb");
    if (!fp) return false;
    size_t n = fread(out_data, sizeof(*out_data), 1u, fp);
    fclose(fp);
    if (n != 1u) return false;
    return out_data->magic == RM_SAVE_MAGIC && out_data->version == RM_SAVE_VERSION;
}

void rm_pc_save_delete(bool is_career) {
    remove(save_path(is_career));
}

bool rm_pc_records_write(const RmRecordsSaveData *data) {
    if (!data) return false;
    mkdir("saves", 0755);
    FILE *fp = fopen("saves/records.sav", "wb");
    if (!fp) return false;
    size_t n = fwrite(data, sizeof(*data), 1u, fp);
    fclose(fp);
    return n == 1u;
}

bool rm_pc_records_read(RmRecordsSaveData *out_data) {
    if (!out_data) return false;
    FILE *fp = fopen("saves/records.sav", "rb");
    if (!fp) return false;
    size_t n = fread(out_data, sizeof(*out_data), 1u, fp);
    fclose(fp);
    if (n != 1u) return false;
    return out_data->magic == RM_RECORDS_MAGIC && out_data->version == RM_RECORDS_VERSION;
}
