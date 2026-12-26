/* Optional local player. Uses Studio's installed runner without networking.
 * No ROMs or cores are embedded in the preview or CW05 pack. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
extern void curator_world_set_player(int (*callback)(const char *));
static struct {
    int (*init)(const char *,const char *,const uint8_t *,size_t,uint32_t,const char *,const char *,void *);
    int (*step)(uint32_t,uint16_t *,unsigned *,unsigned *,int16_t *,size_t,size_t *);
    void (*status)(int *,size_t *,int *,int *,int *,uint32_t *,uint32_t *,uint32_t *,
                   uint32_t *,uint32_t *,double *,double *,char *,size_t,char *,size_t);
    void (*stop)(void);
    SDL_Texture *image;
    SDL_AudioStream *sound;
    uint16_t *pixels;
    unsigned w,h;
    int active,armed;
    double fps;
} player;
static SDL_Window *game_window;
static SDL_Renderer *game_renderer;

static void game_stop(void) {
    if (!player.active) return;
    player.active=0;
    player.stop();
    if (player.image) SDL_DestroyTexture(player.image);
    if (player.sound) SDL_FreeAudioStream(player.sound);
    player.sound=NULL;
    player.image=NULL;
    SDL_free(player.pixels);
    if (audio) SDL_ClearQueuedAudio(audio);
    SDL_SetWindowFullscreen(game_window,0);
    SDL_RenderSetIntegerScale(game_renderer,SDL_TRUE);
}

static int game_start(const char *id) {
    const char *extension=NULL, *core=NULL;
    int system=0;
    if (!strncmp(id,"snes_",5)) { extension=".sfc"; core="snes9x"; system=2; }
    else if (!strncmp(id,"sega_",5)) { extension=".md"; core="genesis_plus_gx"; system=5; }
    if (!system || strspn(id,"abcdefghijklmnopqrstuvwxyz0123456789_")!=strlen(id)) return 0;
    char path[1024],library[1024];
    snprintf(path,sizeof(path),"%s/%s%s",CW_GAMES_DIR,id,extension);
    snprintf(library,sizeof(library),"%s/%s_libretro.dylib",CW_CORES_DIR,core);
    size_t size=0;
    uint8_t *data=SDL_LoadFile(path,&size);
    if (!data) return 0;
    int result=player.init(library,path,data,size,system,CW_GAMES_DIR,CW_GAMES_DIR,NULL);
    SDL_free(data);
    if (result) return 0;
    player.active=1;
    player.armed=0;
    double rate=44100;
    player.status(NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,&rate,&player.fps,NULL,0,NULL,0);
    player.sound=SDL_NewAudioStream(AUDIO_S16SYS,2,(int)(rate+.5),AUDIO_S16SYS,2,44100);
    player.pixels=SDL_malloc(1024*1024*2);
    if (!player.pixels) { game_stop(); return 0; }
    if (audio) SDL_ClearQueuedAudio(audio);
    SDL_RenderSetIntegerScale(game_renderer,SDL_FALSE);
    SDL_SetWindowFullscreen(game_window,SDL_WINDOW_FULLSCREEN_DESKTOP);
    return 1;
}

static int player_prepare(SDL_Window *w,SDL_Renderer *r) {
    game_window=w;
    game_renderer=r;
    void *lib=dlopen(CW_RUNNER,RTLD_NOW|RTLD_LOCAL);
    if (!lib) return 0;
    player.init=dlsym(lib,"curator_ra_init");
    player.step=dlsym(lib,"curator_ra_step");
    player.stop=dlsym(lib,"curator_ra_shutdown");
    player.status=dlsym(lib,"curator_ra_get_status");
    if (!player.init || !player.step || !player.stop || !player.status) return 0;
    curator_world_set_player(game_start);
    return 1;
}

static int game_step(unsigned mask) {
    unsigned w=0,h=0;
    size_t count=0;
    int16_t pcm[16384];
    if (!mask) player.armed=1;
    if (player.step(player.armed ? mask : 0,player.pixels,&w,&h,pcm,8192,&count)) return 0;
    if (player.sound && audio) {
        SDL_AudioStreamPut(player.sound,pcm,(int)count*4);
        int bytes=SDL_AudioStreamGet(player.sound,pcm,sizeof(pcm));
        if (bytes>0) samples(pcm,bytes/4);
    }
    if (!w || !h) return 1;
    if (!player.image || w!=player.w || h!=player.h) {
        if (player.image) SDL_DestroyTexture(player.image);
        player.image=SDL_CreateTexture(game_renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,w,h);
        player.w=w;
        player.h=h;
    }
    return player.image && !SDL_UpdateTexture(player.image,NULL,player.pixels,w*2);
}
