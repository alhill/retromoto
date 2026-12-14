#include "../../core/game.h"
#include "../../core/track.h"
#include "audio_pc.h"
#include "controls_pc.h"
#include "json_loader.h"
#include "save_pc.h"
#include "sdl2_abi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

static RmSession g_session;
static RmFramebuffer g_fb;
static uint32_t g_argb_fb[RM_SCREEN_W * RM_SCREEN_H];

static void fb_to_argb8888(const RmFramebuffer *fb, uint32_t *out_argb) {
    uint32_t lut[RM_PALETTE_SIZE];
    for (int i = 0; i < RM_PALETTE_SIZE; ++i) {
        lut[i] = rm_md_color_to_argb8888(fb->cram[i]);
    }
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        out_argb[i] = lut[fb->pixels[i] & 63u];
    }
}

static bool write_ppm_p6(const char *path, const RmFramebuffer *fb) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    fprintf(fp, "P6\n%d %d\n255\n", RM_SCREEN_W, RM_SCREEN_H);
    uint8_t rgb[3];
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        uint32_t c = rm_md_color_to_argb8888(fb->cram[fb->pixels[i] & 63u]);
        rgb[0] = (uint8_t)((c >> 16) & 0xFFu);
        rgb[1] = (uint8_t)((c >> 8) & 0xFFu);
        rgb[2] = (uint8_t)(c & 0xFFu);
        fwrite(rgb, 1u, 3u, fp);
    }
    fclose(fp);
    return true;
}

static void fill_demo_input(const RmSession *s, RmInputState *in) {
    memset(in, 0, sizeof(*in));
    in->throttle = true;
    const RmRiderState *ply = &s->riders[s->player_rider_idx];
    RmTrackSample smp;
    rm_track_sample(&s->track, ply->z + FX_FROM_INT(24), &smp);
    if (smp.curve > FX_FROM_MILLI(150)) {
        in->steer_right = true;
    } else if (smp.curve < -FX_FROM_MILLI(150)) {
        in->steer_left = true;
    } else if (ply->lateral_x > FX_FROM_MILLI(120)) {
        in->steer_left = true;
    } else if (ply->lateral_x < -FX_FROM_MILLI(120)) {
        in->steer_right = true;
    }
}

static void ensure_data_cwd(const char *argv0) {
    if (access("data/bikes.json", R_OK) == 0) {
        return;
    }
    char exe_path[4096];
    bool have_path = false;
#ifdef __APPLE__
    uint32_t sz = (uint32_t)sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &sz) == 0) {
        have_path = true;
    }
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1u);
    if (n > 0) {
        exe_path[n] = '\0';
        have_path = true;
    }
#endif
    if (!have_path && argv0 != NULL && argv0[0] != '\0') {
        snprintf(exe_path, sizeof(exe_path), "%s", argv0);
        have_path = true;
    }
    if (!have_path) {
        return;
    }
    char *slash = strrchr(exe_path, '/');
    if (slash != NULL) {
        *slash = '\0';
        if (exe_path[0] != '\0') {
            (void)chdir(exe_path);
        }
    }
}

int main(int argc, char **argv) {
    RmSessionConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode = RM_MODE_SINGLE_RACE;
    cfg.transmission = RM_TRANS_AUTO;
    cfg.bg_mode = RM_BG_PC_ANIMATED;
    cfg.difficulty = RM_DIFF_NORMAL;
    cfg.laps = 3u;
    cfg.rng_seed = 0x19900500u;
    cfg.start_in_menu = true;
    cfg.game_speed_pct = 85u;

    int headless_frames = 0;
    int headless_sdl_frames = 0;
    bool demo_input = false;
    const char *dump_ppm_path = NULL;
    const char *custom_track_path = NULL;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--manual") == 0) cfg.transmission = RM_TRANS_MANUAL;
        else if (strcmp(argv[i], "--classic-bg") == 0) cfg.bg_mode = RM_BG_MEGADRIVE_CLASSIC;
        else if (strcmp(argv[i], "--quickrace") == 0) {
            cfg.skip_pre_grid = true;
            cfg.start_in_menu = false;
        } else if (strcmp(argv[i], "--no-countdown") == 0) cfg.skip_countdown = true;
        else if (strcmp(argv[i], "--demo-input") == 0) demo_input = true;
        else if (strcmp(argv[i], "--track") == 0 && i + 1 < argc) {
            custom_track_path = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headless_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--headless-sdl") == 0 && i + 1 < argc) {
            headless_sdl_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--dump-ppm") == 0 && i + 1 < argc) {
            dump_ppm_path = argv[++i];
        }
    }

    ensure_data_cwd(argc > 0 ? argv[0] : NULL);

    RmBikeSpec bikes[RM_MAX_BIKES];
    uint8_t bike_count = 0;
    if (!rm_json_load_bikes("data/bikes.json", bikes, &bike_count)) {
        fprintf(stderr, "Failed to load data/bikes.json\n");
        return 1;
    }

    RmPilotSpec pilots[RM_MAX_PILOTS];
    uint8_t pilot_count = 0;
    if (!rm_json_load_pilots("data/pilots.json", bikes, bike_count, pilots, &pilot_count)) {
        fprintf(stderr, "Failed to load data/pilots.json\n");
        return 1;
    }

    static RmTrackSection sections_pool[RM_MAX_TRACKS][RM_MAX_SECTIONS];
    static RmTrackDef track_defs[RM_MAX_TRACKS];
    uint8_t track_count = 0u;
    if (custom_track_path) {
        if (rm_json_load_track(custom_track_path, &track_defs[0], sections_pool[0], RM_MAX_SECTIONS)) {
            track_count = 1u;
        }
    } else {
        track_count = rm_json_load_all_tracks("data/tracks", track_defs, sections_pool, RM_MAX_TRACKS);
    }
    if (track_count == 0u) {
        fprintf(stderr, "Failed to load any track from data/tracks/\n");
        return 1;
    }

    if (!rm_session_init_full(&g_session, track_defs, track_count, bikes, bike_count, pilots, pilot_count, &cfg)) {
        fprintf(stderr, "Failed to initialize game session\n");
        return 1;
    }
    g_session.has_champ_save = rm_pc_save_exists(false);
    g_session.has_career_save = rm_pc_save_exists(true);
    rm_pc_audio_load_settings(&g_session.sound);
    if (!custom_track_path) {
        RmRecordsSaveData rec;
        if (rm_pc_records_read(&rec)) {
            rm_session_import_records(&g_session, &rec);
        }
    }

    if (headless_frames > 0) {
        RmAudioState au;
        RmInputState in;
        for (int f = 0; f < headless_frames; ++f) {
            if (demo_input) fill_demo_input(&g_session, &in);
            else memset(&in, 0, sizeof(in));
            rm_session_step(&g_session, &in, (f + 1 == headless_frames) ? &g_fb : NULL, &au);
        }
        if (dump_ppm_path) {
            if (!write_ppm_p6(dump_ppm_path, &g_fb)) {
                fprintf(stderr, "Failed to write PPM %s\n", dump_ppm_path);
                return 1;
            }
        }
        return 0;
    }

    RmSdlApi sdl;
    memset(&sdl, 0, sizeof(sdl));
    if (!rm_sdl_load(&sdl)) {
        fprintf(stderr, "Failed to load libSDL2-2.0.so.0\n");
        return 1;
    }

    if (RM_SDL_CALL(&sdl, Init, SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", RM_SDL_CALL(&sdl, GetError));
        rm_sdl_unload(&sdl);
        return 1;
    }

    RM_SDL_CALL(&sdl, SetHint, SDL_HINT_RENDER_SCALE_QUALITY, "0");

    SDL_Window *win = RM_SDL_CALL(&sdl, CreateWindow,
                                  "RetroMoto (320x224 @ 60fps)",
                                  (int)SDL_WINDOWPOS_CENTERED,
                                  (int)SDL_WINDOWPOS_CENTERED,
                                  RM_SCREEN_W * 3,
                                  RM_SCREEN_H * 3,
                                  SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", RM_SDL_CALL(&sdl, GetError));
        RM_SDL_CALL(&sdl, Quit);
        rm_sdl_unload(&sdl);
        return 1;
    }

    SDL_Renderer *ren = RM_SDL_CALL(&sdl, CreateRenderer, win, -1,
                                    SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) {
        ren = RM_SDL_CALL(&sdl, CreateRenderer, win, -1, 0);
    }
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", RM_SDL_CALL(&sdl, GetError));
        RM_SDL_CALL(&sdl, DestroyWindow, win);
        RM_SDL_CALL(&sdl, Quit);
        rm_sdl_unload(&sdl);
        return 1;
    }

    RM_SDL_CALL(&sdl, RenderSetLogicalSize, ren, RM_SCREEN_W, RM_SCREEN_H);
    RM_SDL_CALL(&sdl, RenderSetIntegerScale, ren, 1);

    SDL_Texture *tex = RM_SDL_CALL(&sdl, CreateTexture, ren,
                                   SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   RM_SCREEN_W, RM_SCREEN_H);
    if (!tex) {
        fprintf(stderr, "SDL_CreateTexture failed: %s\n", RM_SDL_CALL(&sdl, GetError));
        RM_SDL_CALL(&sdl, DestroyRenderer, ren);
        RM_SDL_CALL(&sdl, DestroyWindow, win);
        RM_SDL_CALL(&sdl, Quit);
        rm_sdl_unload(&sdl);
        return 1;
    }

    RmPcAudio audio;
    rm_pc_audio_init(&audio, &sdl);

    SDL_GameController *gc = NULL;
    int num_joy = RM_SDL_CALL(&sdl, NumJoysticks);
    for (int j = 0; j < num_joy; ++j) {
        if (RM_SDL_CALL(&sdl, IsGameController, j)) {
            gc = RM_SDL_CALL(&sdl, GameControllerOpen, j);
            if (gc) break;
        }
    }

    RmPcControls pc_ctrl;
    rm_pc_controls_load(&pc_ctrl);
    rm_pc_controls_sync_ui(&sdl, &pc_ctrl, gc, &g_session);

    uint8_t prev_ks[512];
    memset(prev_ks, 0, sizeof(prev_ks));
    bool prev_pad_inputs[27];
    memset(prev_pad_inputs, 0, sizeof(prev_pad_inputs));

    uint64_t freq = RM_SDL_CALL(&sdl, GetPerformanceFrequency);
    uint64_t frame_ticks = freq / 60u;
    uint64_t next_tick = RM_SDL_CALL(&sdl, GetPerformanceCounter);

    bool prev_up_g = false, prev_dn_g = false, prev_t = false, prev_b = false;
    bool prev_m_up = false, prev_m_dn = false, prev_m_lt = false, prev_m_rt = false, prev_back = false;
    bool prev_start = false, prev_pause = false, prev_restart = false;
    bool running = true;
    int sdl_frame_counter = 0;

    while (running) {
        SDL_Event ev;
        while (RM_SDL_CALL(&sdl, PollEvent, &ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED && gc == NULL) {
                int nj = RM_SDL_CALL(&sdl, NumJoysticks);
                for (int j = 0; j < nj; ++j) {
                    if (RM_SDL_CALL(&sdl, IsGameController, j)) {
                        gc = RM_SDL_CALL(&sdl, GameControllerOpen, j);
                        if (gc) break;
                    }
                }
                rm_pc_controls_sync_ui(&sdl, &pc_ctrl, gc, &g_session);
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && gc != NULL) {
                if (!RM_SDL_CALL(&sdl, GameControllerGetAttached, gc)) {
                    RM_SDL_CALL(&sdl, GameControllerClose, gc);
                    gc = NULL;
                    rm_pc_controls_sync_ui(&sdl, &pc_ctrl, gc, &g_session);
                }
            }
        }

        int num_keys = 0;
        const uint8_t *ks = RM_SDL_CALL(&sdl, GetKeyboardState, &num_keys);

        RmInputState in;
        memset(&in, 0, sizeof(in));

        if (g_session.screen == RM_SCREEN_CONTROLS && g_session.controls_ui.waiting_bind) {
            rm_pc_controls_capture_bind(&sdl, ks, prev_ks, gc, prev_pad_inputs, &pc_ctrl, &g_session);
            prev_start = (ks[SDL_SCANCODE_RETURN] || ks[SDL_SCANCODE_SPACE] ||
                          (gc && rm_pc_controls_eval_pad(&sdl, gc, 0)));
            prev_back = (ks[SDL_SCANCODE_ESCAPE] || ks[SDL_SCANCODE_BACKSPACE] ||
                         (gc && rm_pc_controls_eval_pad(&sdl, gc, 1)));
        } else {
            bool pad_m_up = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 11) || rm_pc_controls_eval_pad(&sdl, gc, 103));
            bool pad_m_dn = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 12) || rm_pc_controls_eval_pad(&sdl, gc, 102));
            bool pad_m_lt = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 13) || rm_pc_controls_eval_pad(&sdl, gc, 101));
            bool pad_m_rt = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 14) || rm_pc_controls_eval_pad(&sdl, gc, 100));
            bool pad_ok   = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 0) || rm_pc_controls_eval_pad(&sdl, gc, 6));
            bool pad_back = (gc != NULL) && (rm_pc_controls_eval_pad(&sdl, gc, 1) || rm_pc_controls_eval_pad(&sdl, gc, 4));

            bool cur_m_up = (ks[SDL_SCANCODE_UP] || ks[SDL_SCANCODE_W] || pad_m_up);
            bool cur_m_dn = (ks[SDL_SCANCODE_DOWN] || ks[SDL_SCANCODE_S] || pad_m_dn);
            bool cur_m_lt = (ks[SDL_SCANCODE_LEFT] || ks[SDL_SCANCODE_A] || pad_m_lt);
            bool cur_m_rt = (ks[SDL_SCANCODE_RIGHT] || ks[SDL_SCANCODE_D] || pad_m_rt);
            bool cur_back = (ks[SDL_SCANCODE_ESCAPE] || ks[SDL_SCANCODE_BACKSPACE] || pad_back);

            if (demo_input) {
                fill_demo_input(&g_session, &in);
            } else {
                in.throttle    = (ks[pc_ctrl.key_scancodes[RM_ACT_THROTTLE]] != 0) || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_THROTTLE]);
                in.brake       = (ks[pc_ctrl.key_scancodes[RM_ACT_BRAKE]] != 0)    || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_BRAKE]);
                in.steer_left  = (ks[pc_ctrl.key_scancodes[RM_ACT_STEER_LEFT]] != 0)  || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_STEER_LEFT]);
                in.steer_right = (ks[pc_ctrl.key_scancodes[RM_ACT_STEER_RIGHT]] != 0) || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_STEER_RIGHT]);
            }

            bool cur_up_g    = (ks[pc_ctrl.key_scancodes[RM_ACT_GEAR_UP]] != 0)   || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_GEAR_UP]);
            bool cur_dn_g    = (ks[pc_ctrl.key_scancodes[RM_ACT_GEAR_DOWN]] != 0) || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_GEAR_DOWN]);
            bool cur_t       = (ks[SDL_SCANCODE_T] != 0);
            bool cur_b       = (ks[SDL_SCANCODE_B] != 0);
            bool cur_start   = (ks[SDL_SCANCODE_RETURN] || ks[SDL_SCANCODE_SPACE] || pad_ok);
            bool cur_pause   = (ks[pc_ctrl.key_scancodes[RM_ACT_PAUSE]] != 0)   || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_PAUSE]);
            bool cur_restart = (ks[pc_ctrl.key_scancodes[RM_ACT_RESTART]] != 0) || rm_pc_controls_eval_pad(&sdl, gc, pc_ctrl.pad_codes[RM_ACT_RESTART]);

            in.gear_up_pressed = cur_up_g && !prev_up_g;
            in.gear_down_pressed = cur_dn_g && !prev_dn_g;
            in.toggle_trans_pressed = cur_t && !prev_t;
            in.toggle_bg_pressed = cur_b && !prev_b;
            in.start_pressed = cur_start && !prev_start;
            in.pause_pressed = cur_pause && !prev_pause;
            in.restart_pressed = cur_restart && !prev_restart;

            in.menu_up_pressed = cur_m_up && !prev_m_up;
            in.menu_down_pressed = cur_m_dn && !prev_m_dn;
            in.menu_up_held = cur_m_up;
            in.menu_down_held = cur_m_dn;
            in.menu_left_pressed = cur_m_lt && !prev_m_lt;
            in.menu_right_pressed = cur_m_rt && !prev_m_rt;
            in.menu_back_pressed = cur_back && !prev_back;

            if (in.menu_back_pressed && g_session.screen == RM_SCREEN_MAIN_MENU) {
                running = false;
            }

            prev_up_g = cur_up_g;
            prev_dn_g = cur_dn_g;
            prev_t = cur_t;
            prev_b = cur_b;
            prev_start = cur_start;
            prev_pause = cur_pause;
            prev_restart = cur_restart;
            prev_m_up = cur_m_up;
            prev_m_dn = cur_m_dn;
            prev_m_lt = cur_m_lt;
            prev_m_rt = cur_m_rt;
            prev_back = cur_back;
        }

        int copy_n = (num_keys > 0 && num_keys < 512) ? num_keys : 290;
        memcpy(prev_ks, ks, (size_t)copy_n);
        rm_pc_controls_snapshot_pad(&sdl, gc, prev_pad_inputs);

        RmAudioState au;
        rm_session_step(&g_session, &in, &g_fb, &au);
        if (g_session.controls_ui.reset_req) {
            g_session.controls_ui.reset_req = false;
            rm_pc_controls_defaults(&pc_ctrl);
            rm_pc_controls_save(&pc_ctrl);
            rm_pc_controls_sync_ui(&sdl, &pc_ctrl, gc, &g_session);
        }
        if (g_session.sound.dirty) {
            g_session.sound.dirty = false;
            rm_pc_audio_save_settings(&g_session.sound);
        }
        if (g_session.records_dirty && !custom_track_path) {
            g_session.records_dirty = false;
            RmRecordsSaveData rec;
            if (rm_session_export_records(&g_session, &rec)) {
                rm_pc_records_write(&rec);
            }
        }
        if (g_session.save_req != 0u) {
            uint8_t req = g_session.save_req;
            g_session.save_req = 0u;
            if (req == 1u || req == 2u) {
                RmSaveData sd;
                if (rm_session_export_save(&g_session, &sd)) {
                    rm_pc_save_write(req == 2u, &sd);
                }
            } else if (req == 3u || req == 4u) {
                rm_pc_save_delete(req == 4u);
            }
            g_session.has_champ_save = rm_pc_save_exists(false);
            g_session.has_career_save = rm_pc_save_exists(true);
        }
        if (g_session.load_req != 0u) {
            uint8_t lreq = g_session.load_req;
            g_session.load_req = 0u;
            RmSaveData sd;
            if (rm_pc_save_read(lreq == 2u, &sd)) {
                rm_session_import_save(&g_session, &sd);
            }
        }
        rm_pc_audio_push_frame(&audio, &sdl, &au);

        fb_to_argb8888(&g_fb, g_argb_fb);
        RM_SDL_CALL(&sdl, UpdateTexture, tex, NULL, g_argb_fb, RM_SCREEN_W * (int)sizeof(uint32_t));
        RM_SDL_CALL(&sdl, RenderClear, ren);
        RM_SDL_CALL(&sdl, RenderCopy, ren, tex, NULL, NULL);
        RM_SDL_CALL(&sdl, RenderPresent, ren);

        sdl_frame_counter++;
        if (headless_sdl_frames > 0 && sdl_frame_counter >= headless_sdl_frames) {
            running = false;
        }

        next_tick += frame_ticks;
        uint64_t now = RM_SDL_CALL(&sdl, GetPerformanceCounter);
        if (next_tick > now) {
            uint64_t rem_ms = ((next_tick - now) * 1000u) / freq;
            if (rem_ms > 0u) {
                RM_SDL_CALL(&sdl, Delay, (uint32_t)rem_ms);
            }
        } else {
            next_tick = now;
        }
    }

    if (dump_ppm_path) {
        write_ppm_p6(dump_ppm_path, &g_fb);
    }

    if (gc) {
        RM_SDL_CALL(&sdl, GameControllerClose, gc);
    }
    rm_pc_audio_shutdown(&audio, &sdl);
    RM_SDL_CALL(&sdl, DestroyTexture, tex);
    RM_SDL_CALL(&sdl, DestroyRenderer, ren);
    RM_SDL_CALL(&sdl, DestroyWindow, win);
    RM_SDL_CALL(&sdl, Quit);
    rm_sdl_unload(&sdl);
    return 0;
}
