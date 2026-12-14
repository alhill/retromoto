#ifndef RM_PC_SDL2_ABI_H
#define RM_PC_SDL2_ABI_H

#include <stdint.h>
#include <stdbool.h>

#ifdef HAVE_SDL2_DEV
#include <SDL.h>

typedef struct {
    int dummy;
} RmSdlApi;

static inline bool rm_sdl_load(RmSdlApi *api) {
    (void)api;
    return true;
}
static inline void rm_sdl_unload(RmSdlApi *api) {
    (void)api;
}

#define RM_SDL_CALL(api, fn, ...) ((void)(api), SDL_##fn(__VA_ARGS__))

#else /* Dynamic dlopen binding against libSDL2-2.0.so.0 */

#include <dlfcn.h>
#include <stddef.h>

#define SDL_INIT_AUDIO 0x00000010u
#define SDL_INIT_VIDEO 0x00000020u
#define SDL_INIT_JOYSTICK 0x00000200u
#define SDL_INIT_GAMECONTROLLER 0x00002000u

#define SDL_WINDOWPOS_CENTERED 0x2FFF0000u
#define SDL_WINDOW_SHOWN 0x00000004u
#define SDL_WINDOW_RESIZABLE 0x00000020u

#define SDL_RENDERER_ACCELERATED 0x00000002u
#define SDL_RENDERER_PRESENTVSYNC 0x00000004u

#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
#define SDL_TEXTUREACCESS_STREAMING 1

#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"

#define SDL_QUIT 0x100u
#define SDL_KEYDOWN 0x300u
#define SDL_CONTROLLERDEVICEADDED 0x653u
#define SDL_CONTROLLERDEVICEREMOVED 0x654u

#define AUDIO_S16LSB 0x8010u

/* Standard SDL2 scancodes */
#define SDL_SCANCODE_A 4
#define SDL_SCANCODE_B 5
#define SDL_SCANCODE_C 6
#define SDL_SCANCODE_D 7
#define SDL_SCANCODE_P 19
#define SDL_SCANCODE_R 21
#define SDL_SCANCODE_S 22
#define SDL_SCANCODE_T 23
#define SDL_SCANCODE_W 26
#define SDL_SCANCODE_X 27
#define SDL_SCANCODE_Z 29
#define SDL_SCANCODE_RETURN 40
#define SDL_SCANCODE_ESCAPE 41
#define SDL_SCANCODE_BACKSPACE 42
#define SDL_SCANCODE_SPACE 44
#define SDL_SCANCODE_RIGHT 79
#define SDL_SCANCODE_LEFT 80
#define SDL_SCANCODE_DOWN 81
#define SDL_SCANCODE_UP 82
#define SDL_SCANCODE_LCTRL 224
#define SDL_SCANCODE_LSHIFT 225

typedef int SDL_bool;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_GameController SDL_GameController;
typedef uint32_t SDL_AudioDeviceID;

typedef union {
    uint32_t type;
    uint8_t padding[56];
} SDL_Event;

typedef struct {
    int freq;
    uint16_t format;
    uint8_t channels;
    uint8_t silence;
    uint16_t samples;
    uint16_t padding;
    uint32_t size;
    void (*callback)(void *userdata, uint8_t *stream, int len);
    void *userdata;
} SDL_AudioSpec;

typedef struct {
    void *handle;
    int (*Init)(uint32_t flags);
    void (*Quit)(void);
    const char *(*GetError)(void);
    SDL_bool (*SetHint)(const char *name, const char *value);
    SDL_Window *(*CreateWindow)(const char *title, int x, int y, int w, int h, uint32_t flags);
    void (*DestroyWindow)(SDL_Window *window);
    SDL_Renderer *(*CreateRenderer)(SDL_Window *window, int index, uint32_t flags);
    void (*DestroyRenderer)(SDL_Renderer *renderer);
    int (*RenderSetLogicalSize)(SDL_Renderer *renderer, int w, int h);
    int (*RenderSetIntegerScale)(SDL_Renderer *renderer, SDL_bool enable);
    SDL_Texture *(*CreateTexture)(SDL_Renderer *renderer, uint32_t format, int access, int w, int h);
    void (*DestroyTexture)(SDL_Texture *texture);
    int (*UpdateTexture)(SDL_Texture *texture, const void *rect, const void *pixels, int pitch);
    int (*RenderClear)(SDL_Renderer *renderer);
    int (*RenderCopy)(SDL_Renderer *renderer, SDL_Texture *texture, const void *srcrect, const void *dstrect);
    void (*RenderPresent)(SDL_Renderer *renderer);
    int (*PollEvent)(SDL_Event *event);
    const uint8_t *(*GetKeyboardState)(int *numkeys);
    const char *(*GetScancodeName)(int scancode);
    int (*NumJoysticks)(void);
    SDL_bool (*IsGameController)(int joystick_index);
    SDL_GameController *(*GameControllerOpen)(int joystick_index);
    void (*GameControllerClose)(SDL_GameController *gamecontroller);
    SDL_bool (*GameControllerGetAttached)(SDL_GameController *gamecontroller);
    uint8_t (*GameControllerGetButton)(SDL_GameController *gamecontroller, int button);
    int16_t (*GameControllerGetAxis)(SDL_GameController *gamecontroller, int axis);
    SDL_AudioDeviceID (*OpenAudioDevice)(const char *device, int iscapture, const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int allowed_changes);
    void (*CloseAudioDevice)(SDL_AudioDeviceID dev);
    void (*PauseAudioDevice)(SDL_AudioDeviceID dev, int pause_on);
    int (*QueueAudio)(SDL_AudioDeviceID dev, const void *data, uint32_t len);
    uint32_t (*GetQueuedAudioSize)(SDL_AudioDeviceID dev);
    void (*ClearQueuedAudio)(SDL_AudioDeviceID dev);
    uint64_t (*GetPerformanceCounter)(void);
    uint64_t (*GetPerformanceFrequency)(void);
    void (*Delay)(uint32_t ms);
} RmSdlApi;

static inline bool rm_sdl_load(RmSdlApi *api) {
    api->handle = dlopen("libSDL2-2.0.so.0", RTLD_NOW);
    if (!api->handle) {
        api->handle = dlopen("/usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0", RTLD_NOW);
    }
    if (!api->handle) {
        return false;
    }

#define RM_LOAD_SYM(name)                                                      \
    do {                                                                       \
        void *sym = dlsym(api->handle, "SDL_" #name);                          \
        if (!sym) {                                                            \
            dlclose(api->handle);                                              \
            api->handle = NULL;                                                \
            return false;                                                      \
        }                                                                      \
        *(void **)(&api->name) = sym;                                          \
    } while (0)

    RM_LOAD_SYM(Init);
    RM_LOAD_SYM(Quit);
    RM_LOAD_SYM(GetError);
    RM_LOAD_SYM(SetHint);
    RM_LOAD_SYM(CreateWindow);
    RM_LOAD_SYM(DestroyWindow);
    RM_LOAD_SYM(CreateRenderer);
    RM_LOAD_SYM(DestroyRenderer);
    RM_LOAD_SYM(RenderSetLogicalSize);
    RM_LOAD_SYM(RenderSetIntegerScale);
    RM_LOAD_SYM(CreateTexture);
    RM_LOAD_SYM(DestroyTexture);
    RM_LOAD_SYM(UpdateTexture);
    RM_LOAD_SYM(RenderClear);
    RM_LOAD_SYM(RenderCopy);
    RM_LOAD_SYM(RenderPresent);
    RM_LOAD_SYM(PollEvent);
    RM_LOAD_SYM(GetKeyboardState);
    RM_LOAD_SYM(GetScancodeName);
    RM_LOAD_SYM(NumJoysticks);
    RM_LOAD_SYM(IsGameController);
    RM_LOAD_SYM(GameControllerOpen);
    RM_LOAD_SYM(GameControllerClose);
    RM_LOAD_SYM(GameControllerGetAttached);
    RM_LOAD_SYM(GameControllerGetButton);
    RM_LOAD_SYM(GameControllerGetAxis);
    RM_LOAD_SYM(OpenAudioDevice);
    RM_LOAD_SYM(CloseAudioDevice);
    RM_LOAD_SYM(PauseAudioDevice);
    RM_LOAD_SYM(QueueAudio);
    RM_LOAD_SYM(GetQueuedAudioSize);
    RM_LOAD_SYM(ClearQueuedAudio);
    RM_LOAD_SYM(GetPerformanceCounter);
    RM_LOAD_SYM(GetPerformanceFrequency);
    RM_LOAD_SYM(Delay);
#undef RM_LOAD_SYM

    return true;
}

static inline void rm_sdl_unload(RmSdlApi *api) {
    if (api->handle) {
        dlclose(api->handle);
        api->handle = NULL;
    }
}

#define RM_SDL_CALL(api, fn, ...) ((api)->fn(__VA_ARGS__))

#endif /* HAVE_SDL2_DEV */

#endif /* RM_PC_SDL2_ABI_H */
