#include "controls_pc.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

static const char *CONTROLS_PATH = "saves/controls.cfg";

/* 15 buttons (0..14) + 12 axis directions (0..5 +/- => 15..26) = 27 inputs */
#define RM_PAD_INPUT_COUNT 27

void rm_pc_controls_defaults(RmPcControls *ctrl) {
    if (!ctrl) return;
    memset(ctrl, 0, sizeof(*ctrl));
    ctrl->magic = RM_CONTROLS_MAGIC;
    ctrl->version = RM_CONTROLS_VERSION;

    ctrl->key_scancodes[RM_ACT_THROTTLE] = SDL_SCANCODE_UP;
    ctrl->key_scancodes[RM_ACT_BRAKE] = SDL_SCANCODE_DOWN;
    ctrl->key_scancodes[RM_ACT_STEER_LEFT] = SDL_SCANCODE_LEFT;
    ctrl->key_scancodes[RM_ACT_STEER_RIGHT] = SDL_SCANCODE_RIGHT;
    ctrl->key_scancodes[RM_ACT_GEAR_UP] = SDL_SCANCODE_Z;
    ctrl->key_scancodes[RM_ACT_GEAR_DOWN] = SDL_SCANCODE_X;
    ctrl->key_scancodes[RM_ACT_PAUSE] = SDL_SCANCODE_P;
    ctrl->key_scancodes[RM_ACT_RESTART] = SDL_SCANCODE_R;

    /* Gamepad defaults: RT=110, LT=108, LX-=101, LX+=100, RB=10, LB=9, START=6, BACK=4 */
    ctrl->pad_codes[RM_ACT_THROTTLE] = 110;
    ctrl->pad_codes[RM_ACT_BRAKE] = 108;
    ctrl->pad_codes[RM_ACT_STEER_LEFT] = 101;
    ctrl->pad_codes[RM_ACT_STEER_RIGHT] = 100;
    ctrl->pad_codes[RM_ACT_GEAR_UP] = 10;
    ctrl->pad_codes[RM_ACT_GEAR_DOWN] = 9;
    ctrl->pad_codes[RM_ACT_PAUSE] = 6;
    ctrl->pad_codes[RM_ACT_RESTART] = 4;
}

bool rm_pc_controls_load(RmPcControls *ctrl) {
    if (!ctrl) return false;
    rm_pc_controls_defaults(ctrl);
    FILE *fp = fopen(CONTROLS_PATH, "rb");
    if (!fp) return false;
    RmPcControls tmp;
    size_t n = fread(&tmp, sizeof(tmp), 1u, fp);
    fclose(fp);
    if (n != 1u || tmp.magic != RM_CONTROLS_MAGIC || tmp.version != RM_CONTROLS_VERSION) {
        return false;
    }
    *ctrl = tmp;
    return true;
}

bool rm_pc_controls_save(const RmPcControls *ctrl) {
    if (!ctrl) return false;
    mkdir("saves", 0755);
    FILE *fp = fopen(CONTROLS_PATH, "wb");
    if (!fp) return false;
    size_t n = fwrite(ctrl, sizeof(*ctrl), 1u, fp);
    fclose(fp);
    return n == 1u;
}

static void format_key_label(RmSdlApi *sdl, int32_t scancode, char out[12]) {
    const char *name = (scancode > 0) ? RM_SDL_CALL(sdl, GetScancodeName, scancode) : NULL;
    if (!name || name[0] == '\0') {
        snprintf(out, 12, "KEY %d", scancode);
        return;
    }
    size_t k = 0u;
    for (size_t i = 0u; name[i] != '\0' && k + 1u < 12u; ++i) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        out[k++] = c;
    }
    out[k] = '\0';
}

static void format_pad_label(int16_t code, char out[12]) {
    static const char *const btn_names[15] = {
        "A", "B", "X", "Y", "BACK", "GUIDE", "START",
        "L3", "R3", "LB", "RB", "DPAD-UP", "DPAD-DN", "DPAD-LT", "DPAD-RT"
    };
    static const char *const axis_names[12] = {
        "LX+", "LX-", "LY+", "LY-", "RX+", "RX-", "RY+", "RY-", "LT", "LT-", "RT", "RT-"
    };
    if (code >= 0 && code < 15) {
        snprintf(out, 12, "%s", btn_names[code]);
    } else if (code >= 100 && code < 112) {
        snprintf(out, 12, "%s", axis_names[code - 100]);
    } else {
        snprintf(out, 12, "NONE");
    }
}

void rm_pc_controls_sync_ui(RmSdlApi *sdl, const RmPcControls *ctrl, SDL_GameController *gc, RmSession *session) {
    if (!ctrl || !session) return;
    session->controls_ui.gamepad_connected = (gc != NULL && RM_SDL_CALL(sdl, GameControllerGetAttached, gc));
    for (uint8_t i = 0u; i < RM_CTRL_ACT_COUNT; ++i) {
        format_key_label(sdl, ctrl->key_scancodes[i], session->controls_ui.key_labels[i]);
        format_pad_label(ctrl->pad_codes[i], session->controls_ui.pad_labels[i]);
    }
}

bool rm_pc_controls_eval_pad(RmSdlApi *sdl, SDL_GameController *gc, int16_t code) {
    if (!gc) return false;
    if (code >= 0 && code < 15) {
        return RM_SDL_CALL(sdl, GameControllerGetButton, gc, (int)code) != 0u;
    }
    if (code >= 100 && code < 112) {
        int axis = (code - 100) / 2;
        int is_neg = (code - 100) % 2;
        int16_t v = RM_SDL_CALL(sdl, GameControllerGetAxis, gc, axis);
        return is_neg ? (v < -16000) : (v > 16000);
    }
    return false;
}

static int16_t index_to_pad_code(int idx) {
    if (idx < 15) return (int16_t)idx;
    return (int16_t)(100 + (idx - 15));
}

void rm_pc_controls_snapshot_pad(RmSdlApi *sdl, SDL_GameController *gc, bool *out_pad_inputs) {
    for (int i = 0; i < RM_PAD_INPUT_COUNT; ++i) {
        out_pad_inputs[i] = rm_pc_controls_eval_pad(sdl, gc, index_to_pad_code(i));
    }
}

void rm_pc_controls_capture_bind(RmSdlApi *sdl,
                                 const uint8_t *ks,
                                 const uint8_t *prev_ks,
                                 SDL_GameController *gc,
                                 const bool *prev_pad_inputs,
                                 RmPcControls *ctrl,
                                 RmSession *session) {
    if (!session->controls_ui.waiting_bind) return;

    if (ks[SDL_SCANCODE_ESCAPE] && !prev_ks[SDL_SCANCODE_ESCAPE]) {
        session->controls_ui.waiting_bind = false;
        return;
    }

    uint8_t act = session->controls_ui.cursor;
    if (act >= RM_CTRL_ACT_COUNT) {
        session->controls_ui.waiting_bind = false;
        return;
    }

    if (session->controls_ui.tab == 0u) {
        for (int sc = 4; sc < 285; ++sc) {
            if (sc == SDL_SCANCODE_ESCAPE) continue;
            if (ks[sc] && !prev_ks[sc]) {
                ctrl->key_scancodes[act] = sc;
                rm_pc_controls_save(ctrl);
                rm_pc_controls_sync_ui(sdl, ctrl, gc, session);
                session->controls_ui.waiting_bind = false;
                return;
            }
        }
    } else if (gc != NULL) {
        for (int i = 0; i < RM_PAD_INPUT_COUNT; ++i) {
            int16_t code = index_to_pad_code(i);
            bool cur = rm_pc_controls_eval_pad(sdl, gc, code);
            if (cur && !prev_pad_inputs[i]) {
                ctrl->pad_codes[act] = code;
                rm_pc_controls_save(ctrl);
                rm_pc_controls_sync_ui(sdl, ctrl, gc, session);
                session->controls_ui.waiting_bind = false;
                return;
            }
        }
    }
}
