/* Local desktop playtest. Link against a preview build with an isolated SD_ROOT. */
#include <SDL.h>
#include "libretro.h"

extern void curator_qa_goto(int, int, int, int);
extern int curator_qa_screen(void);
extern void curator_qa_set_prefs(int,int,int,int,int);

static SDL_Texture *texture;
static SDL_AudioDeviceID audio;
static unsigned buttons;
static bool done;
static unsigned mapping[12]={0,1,2,3,4,5,6,7,8,9,10,11};

static int profile(void) {
    const char *name=getenv("CW_CONTROL_PROFILE");
    if (!name) return 1;
    FILE *f=fopen(name,"r");
    if (!f) return 0;
    unsigned used=0;
    for (int i=0;i<12;i++) {
        if (fscanf(f,"%u",&mapping[i])!=1 || mapping[i]>=12) break;
        used|=1u<<mapping[i];
    }
    fclose(f);
    return used==4095;
}

static unsigned mapped(unsigned keyboard,unsigned pad) {
    unsigned mask=0;
    for(int i=0;i<12;i++) if ((keyboard|pad)&(1u<<i)) mask|=1u<<mapping[i];
    return mask;
}

    static const SDL_Scancode map[] = {
        SDL_SCANCODE_X, SDL_SCANCODE_Y, SDL_SCANCODE_TAB, SDL_SCANCODE_SPACE,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_Z, SDL_SCANCODE_C, SDL_SCANCODE_Q, SDL_SCANCODE_E
    };
    static const SDL_GameControllerButton padmap[] = {
        SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER
    };
static unsigned decode(const Uint8 *k,const Uint8 *ctl) {
    unsigned kb=0,pad=0;
    for (int i=0;i<12;i++) {
        if (k[map[i]]) kb|=1u<<i;
        if (ctl[padmap[i]]) pad|=1u<<i;
    }
    return mapped(kb,pad);
}

static int replay(const char *name) {
    FILE *f=fopen(name,"r");
    if (!f) return 8;
    unsigned mask,count=0;
    int c=fgetc(f);
    if (c=='[') while (fscanf(f,"%u",&mask)==1) {
        Uint8 kb[SDL_NUM_SCANCODES]={0},ctl[SDL_CONTROLLER_BUTTON_MAX]={0};
        Uint8 empty[SDL_NUM_SCANCODES]={0};
        for (int i=0;i<12;i++) if (mask&(1u<<i)) {
            kb[map[i]]=1;
            ctl[padmap[i]]=1;
        }
        if (mask>4095 || decode(kb,empty)!=decode(empty,ctl) ||
            decode(kb,empty)!=mapped(mask,0)) { fclose(f); return 9; }
        count++;
        c=fgetc(f);
        if (c!=',') break;
    }
    fclose(f);
    return count && c==']' ? 0 : 9;
}

static bool environment(unsigned cmd, void *data) {
    (void)data;
    if (cmd == RETRO_ENVIRONMENT_SHUTDOWN) done = true;
    return cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT || cmd == RETRO_ENVIRONMENT_SHUTDOWN;
}
static void video(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (data && w == 640 && h == 480) SDL_UpdateTexture(texture, NULL, data, (int)pitch);
}
static size_t samples(const int16_t *data, size_t frames) {
    if (audio && SDL_GetQueuedAudioSize(audio) < 16384) SDL_QueueAudio(audio, data, frames*4);
    return frames;
}
#ifdef CW_RUNNER
#include "preview_player.h"
#endif
static void sample(int16_t left, int16_t right) {
    int16_t pair[] = {left,right};
    samples(pair,1);
}
static void poll(void) {}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
    (void)index;
    return !port && device == RETRO_DEVICE_JOYPAD && id < 16 && (buttons & (1u<<id));
}
static unsigned keys(SDL_GameController *pad) {
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    Uint8 ctl[SDL_CONTROLLER_BUTTON_MAX]={0};
    if (pad) for (int i=0;i<12;i++) ctl[padmap[i]]=SDL_GameControllerGetButton(pad,padmap[i]);
    unsigned mask=decode(k,ctl);
    if (k[SDL_SCANCODE_RETURN]) mask |= 1u<<8;
    if (k[SDL_SCANCODE_ESCAPE]) mask |= 1;
    return mask;
}
int main(int argc, char **argv) {
    if (!profile()) return 10;
    if (argc==3 && !strcmp(argv[1],"--check-input")) return replay(argv[2]);
    int neutral=0;
    bool test = argc > 1 && !strcmp(argv[1],"--test");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) return 1;
    SDL_Window *window = SDL_CreateWindow("Curator World    |    Setas   ·   Z conversar   ·   X voltar   ·   Y caderno",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640,480,
        SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE | (test ? SDL_WINDOW_HIDDEN : 0));
    SDL_Renderer *r = SDL_CreateRenderer(window,-1,0);
    if (!r) return 2;
    SDL_RenderSetLogicalSize(r,640,480);
    SDL_RenderSetIntegerScale(r,SDL_TRUE);
    texture = SDL_CreateTexture(r,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,640,480);
    if (!texture) return 3;
    SDL_GameController *pad = SDL_GameControllerOpen(0);
    SDL_AudioSpec spec = {.freq=44100, .format=AUDIO_S16SYS, .channels=2, .samples=1024};
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) audio = SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);
    if (audio) SDL_PauseAudioDevice(audio,0);
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample(sample);
    retro_set_audio_sample_batch(samples);
    retro_set_input_poll(poll);
    retro_set_input_state(input);
    retro_init();
    retro_load_game(NULL);
    curator_qa_set_prefs(1,1,0,0,0);
    curator_qa_goto(0,0,0,0);
    curator_qa_goto(17,0,0,0);
    int result = curator_qa_screen() == 17 ? 0 : 4;
#ifdef CW_RUNNER
    int testing_game=argc>1 && !strcmp(argv[1],"--test-game");
    int ready=player_prepare(window,r), release=0;
    if (testing_game && (!ready || !game_start(argc>2 ? argv[2] : "snes_top_gear"))) return 5;
#endif
    double deadline = SDL_GetTicks();
    for (int tick=0; !done && !result; tick++) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) done = true;
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad && !SDL_GameControllerGetAttached(pad)) {
                SDL_GameControllerClose(pad);
                pad = NULL;
                for (int j=0; !pad && j<SDL_NumJoysticks(); j++)
                    if (SDL_IsGameController(j)) pad=SDL_GameControllerOpen(j);
                neutral=1;
                if (!test) SDL_RaiseWindow(window);
            }
        }
        buttons = test ? 0 : keys(pad);
        if (!buttons) neutral=0;
        if (neutral) buttons=0;
        SDL_Texture *shown=texture;
        double fps=60;
#ifdef CW_RUNNER
        if (player.active) {
            int leave=SDL_GetKeyboardState(NULL)[SDL_SCANCODE_ESCAPE] || (buttons & 12)==12;
            if (leave || !game_step(buttons)) {
                game_stop();
                release=1;
            } else {
                if (player.image) shown=player.image;
                fps=player.fps;
            }
            if (testing_game && tick==100) {
                if (!player.image || !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)) result=6;
                else SDL_Log("Gameplay verified: %u x %u at %.2f Hz",player.w,player.h,player.fps);
                game_stop();
                buttons=0;
                retro_run();
                if (curator_qa_screen()!=17) result=8;
                break;
            }
        } else {
            if (!buttons) release=0;
            if (release) buttons=0;
            retro_run();
            if (testing_game) { result=7; break; }
        }
#else
        retro_run();
#endif
        SDL_RenderClear(r);
        SDL_RenderCopy(r,shown,NULL,NULL);
        SDL_RenderPresent(r);
        if (!curator_qa_screen() || (test && tick == 5)) break;
        deadline += 1000.0/fps;
        double wait = deadline-SDL_GetTicks();
        if (wait > 0) SDL_Delay((Uint32)wait);
        else if (wait < -16) deadline = SDL_GetTicks(); /* Never fast-forward after a slow door read. */
    }
#ifdef CW_RUNNER
    game_stop();
    curator_world_set_player(NULL);
#endif
    retro_deinit();
    if (pad) SDL_GameControllerClose(pad);
    if (audio) SDL_CloseAudioDevice(audio);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
