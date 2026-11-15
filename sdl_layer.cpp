#include "ports/android/touch_controls.h"
#include "sdl_layer.h"
#ifdef VITA
#include "ports/vita/vita_platform.h"
#endif
#ifdef SWITCH
#include "ports/switch/switch_platform.h"
#endif
#ifdef PSP
#include "ports/psp/psp_platform.h"
#include <pspkernel.h>
#include "ports/psp/psp_music.h"
#endif
#ifdef PS3
#include "ports/ps3/ps3_platform.h"
#endif
#include <string>
#include <map>
#include <cstdio>
#include "graphic/fast_blend.h"
// The SDL2 builds: colour key + alpha blits with 32-bit surfaces, see graphic/sdl2_fast_alpha.h. SDL2 has no fast path for that
// combination (it ignores RLE for it), and a profile of the game on a PC showed 77 % of the instructions of a stage going into one such
// blit (the translucent foreground). The code checks itself on the device and falls back to SDL when anything is not as expected.
#if defined(SDL2)
#if defined(PSP)
#define SDL2_FAST_ALPHA_LOG(...) psp_platform::log(__VA_ARGS__)
#elif defined(VITA)
#define SDL2_FAST_ALPHA_LOG(...) vita_platform::log(__VA_ARGS__)
#elif defined(SWITCH)
#define SDL2_FAST_ALPHA_LOG(...) switch_platform::log(__VA_ARGS__)
#else
#define SDL2_FAST_ALPHA_LOG(...) do { std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
#endif
#include "graphic/sdl2_fast_alpha.h"
#define ROCKBOT_SDL2_FAST_ALPHA 1
#endif
// The same for the SDL3 builds (the game's surfaces are all ARGB8888 there), see graphic/sdl3_fast_alpha.h
#if defined(SDL3)
#define SDL3_FAST_ALPHA_LOG(...) do { std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
#include "graphic/sdl3_fast_alpha.h"
#define ROCKBOT_SDL3_FAST_ALPHA 1
#endif
#include <cerrno>
#include <cstring>
#ifdef PS3
#include <sys/systime.h>
#endif

// =============================================
// SDL3
// =============================================
#ifdef SDL3

SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;

static MIX_Mixer *sdl3_mixer = NULL;
static std::map<int, MIX_Track*> sdl3_tracks;
static int sdl3_next_track_id = 0;

static void sdl3_collect_finished_tracks()
{
	// each played sound creates a track: destroy the ones that already finished (they were never freed before)
	for (std::map<int, MIX_Track*>::iterator it = sdl3_tracks.begin(); it != sdl3_tracks.end(); ) {
		if (!MIX_TrackPlaying(it->second) && !MIX_TrackPaused(it->second)) {
			MIX_DestroyTrack(it->second);
			it = sdl3_tracks.erase(it);
		} else {
			++it;
		}
	}
}


int SDLL_SetAlpha(SDL_Surface *surface, Uint32 flag, Uint8 alpha)
{
	SDL_SetSurfaceAlphaMod(surface, alpha);
	return SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_BLEND);
}

static SDL_Surface *sdl3_screen_surface = NULL;

SDL_Surface *SDLL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
	if (window == NULL) {
		window = SDL_CreateWindow(
			"RockBot",
			width,
			height,
			SDL_WINDOW_RESIZABLE);
		renderer = SDL_CreateRenderer(window, NULL);
//		printf("Renderer backend: %s\n", SDL_GetRendererName(renderer));
//		printf("SDL version: %s\n", SDLL_GetCompiledVersion());
	} else {
		SDL_SetWindowSize(window, width, height);
	}

	if (texture) {
		SDL_DestroyTexture(texture);
	}
	texture = SDL_CreateTexture(renderer,
								SDL_PIXELFORMAT_ARGB8888,
								SDL_TEXTUREACCESS_STREAMING,
								width, height);

	if (sdl3_screen_surface) {
		SDL_DestroySurface(sdl3_screen_surface);
	}
	sdl3_screen_surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
	return sdl3_screen_surface;
}

int SDLL_SoftStretch(SDL_Surface *src, SDL_Rect *srcrect,
					 SDL_Surface *dst, SDL_Rect *dstrect)
{
	return SDL_BlitSurfaceScaled(src, srcrect, dst, dstrect, SDL_SCALEMODE_NEAREST);
}

bool SDLL_ScaleInteger(SDL_Surface *src, int src_w, int src_h, SDL_Surface *dst, int dst_x, int dst_y, int factor)
{
	if (src == NULL || dst == NULL || src->format != dst->format || src_w > src->w || src_h > src->h || SDL_SurfaceHasRLE(src) || SDL_SurfaceHasRLE(dst)) {
		return false;
	}
	const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(dst->format);
	if (details == NULL) {
		return false;
	}
	return fast_blend::scale_nearest_int((const uint8_t *)src->pixels, src->pitch, src_w, src_h, details->bytes_per_pixel,
										 (uint8_t *)dst->pixels, dst->pitch, dst->w, dst->h, dst_x, dst_y, factor);
}

SDL_Surface *SDLL_DisplayFormat(SDL_Surface *surface)
{
	return SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ARGB8888);
}

void SDLL_WM_SetCaption(const char *title, const char *icon)
{
	SDL_SetWindowTitle(window, title);
}

SDL_Surface *SDLL_DisplayFormatAlpha(SDL_Surface *surface)
{
	return SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ARGB8888);
}

void SDLL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask)
{
	SDL_SetWindowIcon(window, icon);
}

int SDLL_Flip(SDL_Surface *screen)
{
	SDL_UpdateTexture(texture, NULL, screen->pixels, screen->pitch);
	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, NULL, NULL);
	SDL_RenderPresent(renderer);
	return 0;
}

const char* SDLL_GetKeyName(int key)
{
	SDL_Keycode key_code = (SDL_Keycode)key;
	return SDL_GetKeyName(key_code);
}

const char *SDLL_JoystickName(int device_index)
{
	int count;
	SDL_JoystickID *ids = SDL_GetJoysticks(&count);
	if (device_index < count) {
		return SDL_GetJoystickNameForID(ids[device_index]);
	}
	return "Unknown";
}

int SDLL_Init(Uint32 flags)
{
	return SDL_Init(flags);
}

void SDLL_Quit()
{
	SDL_Quit();
}

int SDLL_NumJoysticks()
{
	int count;
	SDL_GetJoysticks(&count);
	return count;
}

int SDLL_ShowCursor(int toggle)
{
	if (toggle > 0) {
		SDL_ShowCursor();
		return 1;
	} else if (toggle == 0) {
		SDL_HideCursor();
		return 0;
	}
	return SDL_CursorVisible() ? 1 : 0;
}

int SDLL_putenv(const char *variable)
{
	std::string var(variable);
	size_t pos = var.find('=');
	if (pos != std::string::npos) {
		std::string name = var.substr(0, pos);
		std::string val = var.substr(pos + 1);
		return SDL_setenv_unsafe(name.c_str(), val.c_str(), true);
	}
	return -1;
}

SDL_IOStream *SDLL_RWFromFile(const char *file, const char *mode)
{
	return SDL_IOFromFile(file, mode);
}

void SDLL_FreeSurface(SDL_Surface *surface)
{
	SDL_DestroySurface(surface);
}

void SDLL_MarkStaticSurface(SDL_Surface *surface)
{
	(void)surface; // only the SDL2 blit has a table of visible pixels
}

int SDLL_SetColorKey(SDL_Surface *surface, int flag, Uint32 key)
{
	bool enabled = (flag & SDL_SRCCOLORKEY) ? true : false;
	int res = SDL_SetSurfaceColorKey(surface, enabled, key);
	if (flag & SDL_RLEACCEL) {
		SDL_SetSurfaceRLE(surface, true);
	}
	return res;
}

// back to a plain opaque colour-keyed surface (no RLE, no blending, alpha 255), as it is when loaded
void SDLL_SetOpaqueColorKey(SDL_Surface *surface, Uint32 key)
{
	SDL_SetSurfaceRLE(surface, false);
	SDL_SetSurfaceAlphaMod(surface, 255);
	SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_NONE);
	SDL_SetSurfaceColorKey(surface, true, key);
}

int SDLL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
#ifdef ROCKBOT_SDL3_FAST_ALPHA
	if (sdl3_fast_alpha::try_blit(src, srcrect, dst, dstrect) == true) {
		return true;
	}
#endif
	return SDL_BlitSurface(src, srcrect, dst, dstrect);
}

SDL_Surface *SDLL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	(void)flags; (void)depth; (void)Rmask; (void)Gmask; (void)Bmask; (void)Amask;
	return SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
}

int SDLL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color)
{
	return SDL_FillSurfaceRect(dst, dstrect, color);
}

int SDLL_LockSurface(SDL_Surface *surface)
{
	return SDL_LockSurface(surface);
}

void SDLL_UnlockSurface(SDL_Surface *surface)
{
	SDL_UnlockSurface(surface);
}

void SDLL_Delay(Uint32 ms)
{
#ifdef PS3
	sysUsleep(ms * 1000);
#else
	SDL_Delay(ms);
#endif
}

Uint32 SDLL_GetTicks()
{
	return (Uint32)SDL_GetTicks();
}

const char *SDLL_GetError()
{
	return SDL_GetError();
}

int SDLL_PollEvent(SDL_Event *event)
{
	return SDL_PollEvent(event);
}

void SDLL_PumpEvents()
{
	SDL_PumpEvents();
}

SDL_Joystick *SDLL_JoystickOpen(int device_index)
{
	return SDL_OpenJoystick(device_index);
}

void SDLL_JoystickClose(SDL_Joystick *joystick)
{
	SDL_CloseJoystick(joystick);
}

int SDLL_JoystickEventState(int state)
{
	(void)state;
	SDL_SetJoystickEventsEnabled(true);
	return 1;
}

SDL_Surface *SDLL_IMG_Load_RW(SDL_IOStream *src, bool closeio)
{
	return IMG_Load_IO(src, closeio);
}

const char *SDLL_IMG_GetError()
{
	return SDL_GetError();
}

int SDLL_TTF_Init()
{
	return TTF_Init();
}

TTF_Font *SDLL_TTF_OpenFont(const char *file, int size)
{
	return TTF_OpenFont(file, (float)size);
}

TTF_Font *SDLL_TTF_OpenFontRW(SDL_IOStream *src, bool freesrc, int size)
{
	return TTF_OpenFontIO(src, freesrc, (float)size);
}

void SDLL_TTF_SetFontOutline(TTF_Font *font, int outline)
{
	TTF_SetFontOutline(font, outline);
}

SDL_Surface *SDLL_TTF_RenderUTF8_Solid(TTF_Font *font, const char *text, SDL_Color fg)
{
	return TTF_RenderText_Solid(font, text, SDL_strlen(text), fg);
}

SDL_Surface *SDLL_TTF_RenderUTF8_Blended(TTF_Font *font, const char *text, SDL_Color fg)
{
	return TTF_RenderText_Blended(font, text, SDL_strlen(text), fg);
}

const char *SDLL_TTF_GetError()
{
	return SDL_GetError();
}

SDL_Surface *SDLL_zoomSurface(SDL_Surface *src, double zoomx, double zoomy, int smooth)
{
#ifdef HAS_SDL3_GFX
	return zoomSurface(src, zoomx, zoomy, smooth);
#else
	(void)src; (void)zoomx; (void)zoomy; (void)smooth;
	return NULL;
#endif
}

SDL_Surface *SDLL_rotozoomSurface(SDL_Surface *src, double angle, double zoom, int smooth)
{
#ifdef HAS_SDL3_GFX
	return rotozoomSurface(src, angle, zoom, smooth);
#else
	(void)src; (void)angle; (void)zoom; (void)smooth;
	return NULL;
#endif
}

int SDLL_Mix_OpenAudio(int frequency, Uint16 format, int channels, int chunksize)
{
	(void)chunksize;
	if (!MIX_Init()) {
		printf("WARNING: MIX_Init failed.\n");
	}

	SDL_AudioSpec spec;
	SDL_zerop(&spec);
	spec.freq = frequency;
	spec.format = (SDL_AudioFormat)format;
	spec.channels = (Uint8)channels;

	sdl3_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
	if (!sdl3_mixer) return -1;
	return 0;
}

int SDLL_Mix_Volume(int channel, int volume)
{
	(void)channel;
	if (sdl3_mixer) {
		MIX_SetMixerGain(sdl3_mixer, volume / 128.0f);
	}
	return volume;
}

int SDLL_Mix_VolumeMusic(int volume)
{
	if (sdl3_mixer) {
		MIX_SetMixerGain(sdl3_mixer, volume / 128.0f);
	}
	return volume;
}

int SDLL_Mix_PlayMusic(SoundMusic *audio, int loops)
{
	if (!sdl3_mixer) return -1;

	sdl3_collect_finished_tracks();
	MIX_Track *track = MIX_CreateTrack(sdl3_mixer);
	if (!track) return -1;

	MIX_SetTrackAudio(track, (MIX_Audio*)audio);

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, (loops == -1) ? -1 : loops);

	bool ok = MIX_PlayTrack(track, props);
	SDL_DestroyProperties(props);

	int track_id = sdl3_next_track_id++;
	sdl3_tracks[track_id] = track;
	return ok ? 0 : -1;
}

int SDLL_Mix_PlayChannel(int channel, SoundChunk *chunk, int loops)
{
	(void)channel;
	if (!sdl3_mixer) return -1;

	sdl3_collect_finished_tracks();
	MIX_Track *track = MIX_CreateTrack(sdl3_mixer);
	if (!track) return -1;

	MIX_SetTrackAudio(track, (MIX_Audio*)chunk);

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, (loops == -1) ? -1 : loops);

	MIX_PlayTrack(track, props);
	SDL_DestroyProperties(props);

	int track_id = sdl3_next_track_id++;
	sdl3_tracks[track_id] = track;
	return track_id;
}

int SDLL_Mix_PlayChannelTimed(int channel, SoundChunk *chunk, int loops, int ticks)
{
	(void)channel;
	if (!sdl3_mixer) return -1;

	sdl3_collect_finished_tracks();
	MIX_Track *track = MIX_CreateTrack(sdl3_mixer);
	if (!track) return -1;

	MIX_SetTrackAudio(track, (MIX_Audio*)chunk);

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, 0);
	if (ticks > 0) {
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_MAX_MILLISECONDS_NUMBER, ticks);
	}

	MIX_PlayTrack(track, props);
	SDL_DestroyProperties(props);

	int track_id = sdl3_next_track_id++;
	sdl3_tracks[track_id] = track;
	return track_id;
}

int SDLL_Mix_HaltChannel(int channel)
{
	auto it = sdl3_tracks.find(channel);
	if (it != sdl3_tracks.end()) {
		MIX_StopTrack(it->second, 0);
		MIX_DestroyTrack(it->second);
		sdl3_tracks.erase(it);
	}
	return 0;
}

int SDLL_Mix_Playing(int channel)
{
	auto it = sdl3_tracks.find(channel);
	if (it == sdl3_tracks.end()) {
		return 0;
	}
	return MIX_TrackPlaying(it->second) ? 1 : 0;
}

SoundChunk *SDLL_Mix_GetChunk(int channel)
{
	auto it = sdl3_tracks.find(channel);
	if (it == sdl3_tracks.end()) {
		return NULL;
	}
	return MIX_GetTrackAudio(it->second);
}

int SDLL_Mix_HaltMusic()
{
	for (auto &pair : sdl3_tracks) {
		MIX_StopTrack(pair.second, 0);
		MIX_DestroyTrack(pair.second);
	}
	sdl3_tracks.clear();
	return 0;
}

SoundChunk *SDLL_Mix_LoadWAV(const char *file)
{
	return (SoundChunk*)MIX_LoadAudio(sdl3_mixer, file, false);
}

SoundMusic *SDLL_Mix_LoadMUS(const char *file)
{
	return (SoundMusic*)MIX_LoadAudio(sdl3_mixer, file, false);
}

void SDLL_Mix_FreeMusic(SoundMusic *audio)
{
	if (audio) MIX_DestroyAudio((MIX_Audio*)audio);
}

void SDLL_Mix_FreeChunk(SoundChunk *chunk)
{
	if (chunk) MIX_DestroyAudio((MIX_Audio*)chunk);
}

void SDLL_Mix_CloseAudio()
{
	if (sdl3_mixer) {
		MIX_DestroyMixer(sdl3_mixer);
		sdl3_mixer = NULL;
	}
	sdl3_tracks.clear();
}

void SDLL_Mix_Quit()
{
	MIX_Quit();
}

const char *SDLL_Mix_GetError()
{
	return SDL_GetError();
}

// =============================================
// SDL2
// =============================================
#elif defined(SDL2)

SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;

int SDLL_SetAlpha(SDL_Surface *surface, Uint32 flag, Uint8 alpha)
{
	SDL_SetSurfaceAlphaMod(surface, alpha);
	return SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_BLEND);
}

SDL_Surface *SDLL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
	(void)bpp;
	(void)flags;

	int win_w = width;
	int win_h = height;
	Uint32 window_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
#ifdef PSP
	psp_platform::adjust_window_size(width, height, &win_w, &win_h, &window_flags);
#elif defined(VITA)
	win_w = vita_platform::LCD_W;
	win_h = vita_platform::LCD_H;
	window_flags = SDL_WINDOW_SHOWN;
#elif defined(SWITCH)
	switch_platform::adjust_window_size(width, height, &win_w, &win_h, &window_flags);
#elif defined(ANDROID)
	// SDL2 on Android (Pelya's port): the window always is the whole screen, landscape only, and touches must not also arrive as mouse events
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	// Back: by default SDL2 closes the activity at once (no key reaches the game). With the trap the Back button arrives as SDLK_AC_BACK,
	// which inputlib turns into Escape (the key SDL 1.2 sent for it): the in-game menu, not a sudden exit
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
	window_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN;
#endif

	if (texture != NULL) {
		SDL_DestroyTexture(texture);
		texture = NULL;
	}
	if (renderer != NULL) {
		SDL_DestroyRenderer(renderer);
		renderer = NULL;
	}
	if (window != NULL) {
		SDL_DestroyWindow(window);
		window = NULL;
	}

	window = SDL_CreateWindow(
		"RockBot",
		SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
		win_w,
		win_h,
		window_flags);
	if (window == NULL) {
		printf("SDLL_SetVideoMode: SDL_CreateWindow failed: %s\n", SDL_GetError());
		return NULL;
	}

	renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (renderer == NULL) {
		renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
	}
	if (renderer == NULL) {
		renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
	}
	if (renderer == NULL) {
		printf("SDLL_SetVideoMode: SDL_CreateRenderer failed: %s\n", SDL_GetError());
		return NULL;
	}

#ifdef ANDROID
	// No SDL_RenderSetLogicalSize here: with a logical size SDL rescales every touch to the game picture and clamps the ones outside it, and the
	// touch controls are outside it (in the bars at the sides). SDLL_Flip centres the picture itself instead.
#endif

	SDL_RendererInfo info;
	if (SDL_GetRendererInfo(renderer, &info) == 0) {
//		printf("Renderer backend: %s\n", info.name);
	}
//	printf("SDL version: %s window=%dx%d game=%dx%d\n",
//		SDLL_GetCompiledVersion(), win_w, win_h, width, height);

#ifdef PSP
	// ABGR8888 (or RGB565 with rgb565.txt) is the PSP's native texture format. With ARGB8888 SDL converts
	// every pixel on the CPU at every update (about 27 ms per frame); SDLL_Flip converts it itself instead.
	texture = SDL_CreateTexture(renderer,
								psp_platform::use_rgb565() ? SDL_PIXELFORMAT_RGB565 : SDL_PIXELFORMAT_ABGR8888,
#else
	texture = SDL_CreateTexture(renderer,
								SDL_PIXELFORMAT_ARGB8888,
#endif
								SDL_TEXTUREACCESS_STREAMING,
								width, height);
	if (texture == NULL) {
		printf("SDLL_SetVideoMode: SDL_CreateTexture failed: %s\n", SDL_GetError());
		return NULL;
	}

	// SDL2 forbids combining SDL_GetWindowSurface() with a Renderer.
	// Software backbuffer (game res) + present via texture (scaled to window).
	#ifdef PSP
	SDL_Surface *screen = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, psp_platform::SURFACE_FORMAT);
#else
	SDL_Surface *screen = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
#endif
	if (screen == NULL) {
		printf("SDLL_SetVideoMode: SDL_CreateRGBSurfaceWithFormat failed: %s\n", SDL_GetError());
		return NULL;
	}
	SDL_SetSurfaceBlendMode(screen, SDL_BLENDMODE_NONE);
	SDL_FillRect(screen, NULL, SDL_MapRGBA(screen->format, 0, 0, 0, 255));
	return screen;
}

int SDLL_SoftStretch(SDL_Surface *src, SDL_Rect *srcrect,
					 SDL_Surface *dst, SDL_Rect *dstrect)
{
	return SDL_BlitScaled(src, srcrect, dst, dstrect);
}

bool SDLL_ScaleInteger(SDL_Surface *src, int src_w, int src_h, SDL_Surface *dst, int dst_x, int dst_y, int factor)
{
	if (src == NULL || dst == NULL || src->format->format != dst->format->format || src_w > src->w || src_h > src->h
		|| (src->flags & SDL_RLEACCEL) != 0 || (dst->flags & SDL_RLEACCEL) != 0) {
		return false;
	}
	return fast_blend::scale_nearest_int((const uint8_t *)src->pixels, src->pitch, src_w, src_h, dst->format->BytesPerPixel,
										 (uint8_t *)dst->pixels, dst->pitch, dst->w, dst->h, dst_x, dst_y, factor);
}

SDL_Surface *SDLL_DisplayFormat(SDL_Surface *surface)
{
#ifdef PSP
	SDL_Surface *out = SDL_ConvertSurfaceFormat(surface, psp_platform::SURFACE_FORMAT, 0);
#else
	SDL_Surface *out = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ARGB8888, 0);
#endif
	return out;
}

void SDLL_WM_SetCaption(const char *title, const char *icon)
{
	SDL_SetWindowTitle(window, title);
}

SDL_Surface *SDLL_DisplayFormatAlpha(SDL_Surface *surface)
{
#ifdef PSP
	SDL_Surface *out = SDL_ConvertSurfaceFormat(surface, psp_platform::SURFACE_FORMAT, 0);
	psp_platform::adjust_display_format_alpha(out);
#else
	SDL_Surface *out = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ARGB8888, 0);
#endif
	return out;
}

void SDLL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask)
{
	SDL_SetWindowIcon(window, icon);
}

int SDLL_Flip(SDL_Surface *screen)
{
#ifdef PSP
	psp_platform::heartbeat();
	static unsigned int flip_n = 0;
	flip_n++;
	// first frames and then every 2^n-th one: shows how far the video path gets on real hardware
	const bool flip_log = flip_n <= 3 || (flip_n & (flip_n - 1)) == 0;
	const unsigned int t_start = sceKernelGetSystemTimeLow();
	if (flip_log) psp_platform::log("flip #%u begin screen=%p texture=%p renderer=%p", flip_n, (void*)screen, (void*)texture, (void*)renderer);
#endif
	if (screen == NULL || texture == NULL || renderer == NULL) {
		return -1;
	}
#ifdef PSP
	// The screen already is ABGR8888 like the texture: a plain copy. Only the optional 16-bit texture
	// (rgb565.txt) needs a conversion pass.
	const bool use565 = psp_platform::use_rgb565();
	const void *upload_pixels = screen->pixels;
	int upload_pitch = screen->pitch;
	if (use565) {
		static Uint16 *conv16 = NULL;
		static int conv_w = 0, conv_h = 0;
		if (conv16 == NULL || conv_w != screen->w || conv_h != screen->h) {
			SDL_free(conv16);
			conv16 = (Uint16 *)SDL_malloc((size_t)screen->w * screen->h * 2);
			conv_w = screen->w;
			conv_h = screen->h;
			if (conv16 == NULL) {
				return -1;
			}
		}
		for (int y = 0; y < screen->h; y++) {
			const Uint32 *src = (const Uint32 *)((const Uint8 *)screen->pixels + (size_t)y * screen->pitch);
			Uint16 *dst16 = conv16 + (size_t)y * screen->w;
			for (int x = 0; x < screen->w; x++) {
				const Uint32 p = src[x]; // ABGR: red in the low byte
				dst16[x] = (Uint16)(((p << 8) & 0xF800u) | ((p >> 5) & 0x07E0u) | ((p >> 19) & 0x001Fu));
			}
		}
		upload_pixels = conv16;
		upload_pitch = screen->w * 2;
	}
	const unsigned int t_swap = sceKernelGetSystemTimeLow();
	if (SDL_UpdateTexture(texture, NULL, upload_pixels, upload_pitch) != 0) {
		psp_platform::log("flip: SDL_UpdateTexture failed: %s", SDL_GetError());
		return -1;
	}
#else
	if (SDL_UpdateTexture(texture, NULL, screen->pixels, screen->pitch) != 0) {
		return -1;
	}
#endif
#ifdef PSP
	if (flip_log) psp_platform::log("flip #%u texture updated", flip_n);
#endif
#ifdef PSP
	const unsigned int t_upload = sceKernelGetSystemTimeLow();
#endif
	// Copy RGB as-is; ignore per-pixel alpha (avoids empty frame if A was left 0).
	SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
#ifdef PSP
	if (flip_log) psp_platform::log("flip #%u cleared", flip_n);
	SDL_Rect present_rect;
	if (psp_platform::get_present_rect(screen->w, screen->h, &present_rect)) {
		SDL_RenderCopy(renderer, texture, NULL, &present_rect);
	} else {
		SDL_RenderCopy(renderer, texture, NULL, NULL);
	}
	if (flip_log) psp_platform::log("flip #%u copied", flip_n);
#elif defined(ANDROID)
	{
		// the window is wider than the 4:3 game: the picture is centred with its aspect ratio, black bars at the sides (the touch controls go there)
		int out_w = 0, out_h = 0;
		SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
		SDL_Rect dst = { 0, 0, out_w, out_h };
		if (out_w > 0 && out_h > 0 && screen->w > 0 && screen->h > 0) {
			if ((long long)out_w * screen->h > (long long)out_h * screen->w) {
				dst.h = out_h;
				dst.w = (int)((long long)out_h * screen->w / screen->h);
			} else {
				dst.w = out_w;
				dst.h = (int)((long long)out_w * screen->h / screen->w);
			}
			dst.x = (out_w - dst.w) / 2;
			dst.y = (out_h - dst.h) / 2;
		}
		SDL_RenderCopy(renderer, texture, NULL, &dst);
	}
#elif defined(VITA)
	SDL_Rect fixed_rect;
	if (vita_platform::get_present_rect(screen->w, screen->h, &fixed_rect)) {
		SDL_RenderCopy(renderer, texture, NULL, &fixed_rect);
	} else {
		SDL_RenderCopy(renderer, texture, NULL, NULL);
	}
#else
	SDL_RenderCopy(renderer, texture, NULL, NULL);
#endif
#ifdef ROCKBOT_TOUCH_CONTROLS
	touch::instance().draw(renderer); // on-screen touch buttons, on top of the game picture
#endif
#ifdef PSP
	const unsigned int t_copy = sceKernelGetSystemTimeLow();
#endif
	SDL_RenderPresent(renderer);
#ifdef PSP
	psp_platform::flip_timing(t_swap - t_start, t_upload - t_swap, t_copy - t_upload, sceKernelGetSystemTimeLow() - t_copy);
	if (flip_log) psp_platform::log("flip #%u presented", flip_n);
#endif
	return 0;
}

const char* SDLL_GetKeyName(int key)
{
	SDL_Keycode key_code = (SDL_Keycode)key;
	return SDL_GetKeyName(key_code);
}

const char *SDLL_JoystickName(int device_index)
{
	return SDL_JoystickNameForIndex(device_index);
}

int SDLL_Init(Uint32 flags)
{
	return SDL_Init(flags);
}

void SDLL_Quit()
{
	SDL_Quit();
}

int SDLL_NumJoysticks()
{
	return SDL_NumJoysticks();
}

int SDLL_ShowCursor(int toggle)
{
	return SDL_ShowCursor(toggle);
}

int SDLL_putenv(const char *variable)
{
	std::string var(variable);
	size_t pos = var.find('=');
	if (pos != std::string::npos) {
		std::string name = var.substr(0, pos);
		std::string val = var.substr(pos + 1);
		return SDL_setenv(name.c_str(), val.c_str(), 1);
	}
	return -1;
}

SDL_RWops *SDLL_RWFromFile(const char *file, const char *mode)
{
#ifdef PSP
	return psp_platform::rw_from_file(file, mode);
#else
	return SDL_RWFromFile(file, mode);
#endif
}

void SDLL_FreeSurface(SDL_Surface *surface)
{
#ifdef ROCKBOT_SDL2_FAST_ALPHA
	sdl2_fast_alpha::unregister_static(surface);
#endif
	SDL_FreeSurface(surface);
}

// the game will not draw on this surface any more (a translucent foreground layer): blits of it may use a table of its visible pixels
void SDLL_MarkStaticSurface(SDL_Surface *surface)
{
#ifdef ROCKBOT_SDL2_FAST_ALPHA
	sdl2_fast_alpha::register_static(surface);
#else
	(void)surface;
#endif
}

int SDLL_SetColorKey(SDL_Surface *surface, int flag, Uint32 key)
{
	int sdl2_flag = (flag & SDL_SRCCOLORKEY) ? SDL_TRUE : SDL_FALSE;
	int res = SDL_SetColorKey(surface, sdl2_flag, key);
	if (flag & SDL_RLEACCEL) {
		SDL_SetSurfaceRLE(surface, 1);
	}
#ifdef PSP
	psp_platform::prepare_color_key(surface, sdl2_flag);
#endif
	return res;
}

// back to a plain opaque colour-keyed surface (no RLE, no blending, alpha 255), as it is when loaded. An RLE surface with a colour key
// that is drawn with alpha 255 shows the key colour as a solid box on SDL2, so just setting the alpha back to 255 is not enough.
void SDLL_SetOpaqueColorKey(SDL_Surface *surface, Uint32 key)
{
	SDL_SetSurfaceRLE(surface, 0);
	SDL_SetSurfaceAlphaMod(surface, 255);
	SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_NONE);
	SDL_SetColorKey(surface, SDL_TRUE, key);
}

int SDLL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
#ifdef ROCKBOT_SDL2_FAST_ALPHA
	if (sdl2_fast_alpha::try_blit(src, srcrect, dst, dstrect) == true) {
		return 0;
	}
#endif
	return SDL_BlitSurface(src, srcrect, dst, dstrect);
}

SDL_Surface *SDLL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	return SDL_CreateRGBSurface(flags, width, height, depth, Rmask, Gmask, Bmask, Amask);
}

int SDLL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color)
{
	return SDL_FillRect(dst, dstrect, color);
}

int SDLL_LockSurface(SDL_Surface *surface)
{
	return SDL_LockSurface(surface);
}

void SDLL_UnlockSurface(SDL_Surface *surface)
{
	SDL_UnlockSurface(surface);
}

void SDLL_Delay(Uint32 ms)
{
#ifdef PS3
	sysUsleep(ms * 1000);
#else
	SDL_Delay(ms);
#endif
}

Uint32 SDLL_GetTicks()
{
	return SDL_GetTicks();
}

const char *SDLL_GetError()
{
	return SDL_GetError();
}

int SDLL_PollEvent(SDL_Event *event)
{
	return SDL_PollEvent(event);
}

void SDLL_PumpEvents()
{
	SDL_PumpEvents();
}

SDL_Joystick *SDLL_JoystickOpen(int device_index)
{
	return SDL_JoystickOpen(device_index);
}

void SDLL_JoystickClose(SDL_Joystick *joystick)
{
	SDL_JoystickClose(joystick);
}

int SDLL_JoystickEventState(int state)
{
	return SDL_JoystickEventState(state);
}

SDL_Surface *SDLL_IMG_Load_RW(SDL_RWops *src, int freesrc)
{
	return IMG_Load_RW(src, freesrc);
}

const char *SDLL_IMG_GetError()
{
	return IMG_GetError();
}

int SDLL_TTF_Init()
{
	return TTF_Init();
}

TTF_Font *SDLL_TTF_OpenFont(const char *file, int size)
{
	return TTF_OpenFont(file, size);
}

TTF_Font *SDLL_TTF_OpenFontRW(SDL_RWops *src, int freesrc, int size)
{
	return TTF_OpenFontRW(src, freesrc, size);
}

void SDLL_TTF_SetFontOutline(TTF_Font *font, int outline)
{
	TTF_SetFontOutline(font, outline);
}

SDL_Surface *SDLL_TTF_RenderUTF8_Solid(TTF_Font *font, const char *text, SDL_Color fg)
{
	return TTF_RenderUTF8_Solid(font, text, fg);
}

SDL_Surface *SDLL_TTF_RenderUTF8_Blended(TTF_Font *font, const char *text, SDL_Color fg)
{
	return TTF_RenderUTF8_Blended(font, text, fg);
}

const char *SDLL_TTF_GetError()
{
	return TTF_GetError();
}

SDL_Surface *SDLL_zoomSurface(SDL_Surface *src, double zoomx, double zoomy, int smooth)
{
	return zoomSurface(src, zoomx, zoomy, smooth);
}

SDL_Surface *SDLL_rotozoomSurface(SDL_Surface *src, double angle, double zoom, int smooth)
{
	return rotozoomSurface(src, angle, zoom, smooth);
}

int SDLL_Mix_OpenAudio(int frequency, Uint16 format, int channels, int chunksize)
{
#ifdef PSP
	psp_platform::log("Mix_OpenAudio freq=%d format=0x%x ch=%d chunk=%d", frequency, (unsigned)format, channels, chunksize);
	int open_res = Mix_OpenAudio(frequency, format, channels, chunksize);
	psp_platform::log("Mix_OpenAudio -> %d (%s)", open_res, open_res < 0 ? Mix_GetError() : "ok");
	return open_res;
#else
	return Mix_OpenAudio(frequency, format, channels, chunksize);
#endif
}

int SDLL_Mix_Volume(int channel, int volume)
{
	return Mix_Volume(channel, volume);
}

int SDLL_Mix_VolumeMusic(int volume)
{
#ifdef PSP
	psp_music::set_volume(volume);
#endif
	return Mix_VolumeMusic(volume);
}

int SDLL_Mix_PlayMusic(SoundMusic *music, int loops)
{
#ifdef PSP
	if (psp_music::owns(music)) {
		psp_platform::log("play tracker music %p loops=%d", (void*)music, loops);
		return psp_music::play(music, loops);
	}
	psp_music::halt();
	psp_platform::log("Mix_PlayMusic music=%p loops=%d", (void*)music, loops);
	int pm_res = Mix_PlayMusic(music, loops);
	psp_platform::log("Mix_PlayMusic -> %d", pm_res);
	return pm_res;
#else
	return Mix_PlayMusic(music, loops);
#endif
}

int SDLL_Mix_PlayChannel(int channel, SoundChunk *chunk, int loops)
{
#ifdef PSP
	static int sfx_logged = 0;
	if (sfx_logged < 8) { sfx_logged++; psp_platform::log("Mix_PlayChannel ch=%d chunk=%p", channel, (void*)chunk); }
#endif
	return Mix_PlayChannel(channel, chunk, loops);
}

int SDLL_Mix_PlayChannelTimed(int channel, SoundChunk *chunk, int loops, int ticks)
{
	return Mix_PlayChannelTimed(channel, chunk, loops, ticks);
}

int SDLL_Mix_HaltChannel(int channel)
{
	return Mix_HaltChannel(channel);
}

int SDLL_Mix_Playing(int channel)
{
	return Mix_Playing(channel);
}

SoundChunk *SDLL_Mix_GetChunk(int channel)
{
	return Mix_GetChunk(channel);
}

int SDLL_Mix_HaltMusic()
{
#ifdef PSP
	psp_music::halt();
#endif
	return Mix_HaltMusic();
}

SoundChunk *SDLL_Mix_LoadWAV(const char *file)
{
#ifdef PSP
	return psp_platform::load_wav(file);
#else
	return Mix_LoadWAV(file);
#endif
}

SoundMusic *SDLL_Mix_LoadMUS(const char *file)
{
#ifdef PSP
	return psp_platform::load_mus(file);
#else
	return Mix_LoadMUS(file);
#endif
}

void SDLL_Mix_FreeMusic(SoundMusic *music)
{
#ifdef PSP
	if (psp_music::owns(music)) {
		psp_music::free_music(music);
		return;
	}
#endif
	Mix_FreeMusic(music);
}

void SDLL_Mix_FreeChunk(SoundChunk *chunk)
{
	Mix_FreeChunk(chunk);
}

void SDLL_Mix_CloseAudio()
{
	Mix_CloseAudio();
}

void SDLL_Mix_Quit()
{
	Mix_Quit();
}

const char *SDLL_Mix_GetError()
{
	return Mix_GetError();
}

// =============================================
// SDL1
// =============================================
#else

int SDLL_SetAlpha(SDL_Surface *surface, Uint32 flag, Uint8 alpha)
{
#ifdef PS3
	flag &= ~SDL_RLEACCEL; // no RLE on PS3 (see SDLL_DisplayFormat)
#endif
	return SDL_SetAlpha(surface, flag, alpha);
}

SDL_Surface *SDLL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
//	printf("SDL version: %s\n", SDLL_GetCompiledVersion());
//	printf("SDLL_SetVideoMode - Requesting: width=%d, height=%d, bpp=%d, flags=0x%x\n", width, height, bpp, flags);

	SDL_Surface *screen = SDL_SetVideoMode(width, height, bpp, flags);

	if (screen == NULL) {
		const char *error = SDL_GetError();
		printf("SDLL_SetVideoMode - ERROR: Failed to set video mode. SDL_GetError: %s\n", error ? error : "(no error message)");
	} else {
//		printf("SDLL_SetVideoMode - Success: screen=%p, w=%d, h=%d, bpp=%d\n",
//			   (void *)screen, screen->w, screen->h, screen->format->BitsPerPixel);
	}

	return screen;
}

int SDLL_SoftStretch(SDL_Surface *src, SDL_Rect *srcrect,
					 SDL_Surface *dst, SDL_Rect *dstrect)
{
	return SDL_SoftStretch(src, srcrect, dst, dstrect);
}

bool SDLL_ScaleInteger(SDL_Surface *src, int src_w, int src_h, SDL_Surface *dst, int dst_x, int dst_y, int factor)
{
	if (src == NULL || dst == NULL || src->format->BitsPerPixel != dst->format->BitsPerPixel || src->format->Rmask != dst->format->Rmask
		|| src->format->Gmask != dst->format->Gmask || src->format->Bmask != dst->format->Bmask || src_w > src->w || src_h > src->h
		|| (src->flags & SDL_RLEACCEL) != 0 || (dst->flags & SDL_RLEACCEL) != 0) {
		return false;
	}
	if (SDL_MUSTLOCK(src)) { SDL_LockSurface(src); }
	if (SDL_MUSTLOCK(dst)) { SDL_LockSurface(dst); }
	const bool done = fast_blend::scale_nearest_int((const uint8_t *)src->pixels, src->pitch, src_w, src_h, dst->format->BytesPerPixel,
													(uint8_t *)dst->pixels, dst->pitch, dst->w, dst->h, dst_x, dst_y, factor);
	if (SDL_MUSTLOCK(dst)) { SDL_UnlockSurface(dst); }
	if (SDL_MUSTLOCK(src)) { SDL_UnlockSurface(src); }
	return done;
}

SDL_Surface *SDLL_DisplayFormat(SDL_Surface *surface)
{
#ifdef PS3
	// SDL_DisplayFormat() in this SDL 1.3 snapshot converts with SDL_RLEACCEL, which
	// makes every loaded surface RLE-encoded. Its RLE blitter draws smeared, repeated
	// copies when the source rectangle is offset (tilesets, backgrounds) on this
	// big-endian build, and RLE surfaces have no pixel data until locked. Convert to
	// the display format without RLE instead.
	SDL_Surface *video = SDL_GetVideoSurface();
	if (video != NULL) {
		return SDL_ConvertSurface(surface, video->format, SDL_SWSURFACE);
	}
#endif
	return SDL_DisplayFormat(surface);
}

void SDLL_WM_SetCaption(const char *title, const char *icon)
{
	SDL_WM_SetCaption(title, icon);
}

SDL_Surface *SDLL_DisplayFormatAlpha(SDL_Surface *surface)
{
#ifdef PS3
	// Like SDL_DisplayFormat above: the snapshot's SDL_DisplayFormatAlpha() is SDL_ConvertSurface(.., ARGB8888, SDL_RLEACCEL), which
	// RLE-encodes the result (no pixel data until locked, wrong blits on this build). Same conversion without RLE.
	SDL_Surface *format_holder = SDL_CreateRGBSurface(SDL_SWSURFACE, 1, 1, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000);
	if (format_holder != NULL) {
		SDL_Surface *converted = SDL_ConvertSurface(surface, format_holder->format, SDL_SWSURFACE | SDL_SRCALPHA);
		SDL_FreeSurface(format_holder);
		return converted;
	}
#endif
	return SDL_DisplayFormatAlpha(surface);
}

void SDLL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask)
{
	SDL_WM_SetIcon(icon, NULL);
}

int SDLL_Flip(SDL_Surface *screen)
{
#ifdef PS3
	// SDL_PSL1GHT's 64 KB RSX command buffer fills up after 256 flips and the
	// game then hangs; wrap it before that happens (see ports/ps3/ps3_platform.cpp).
	ps3_platform::flip_phase("rsx command buffer guard");
	ps3_platform::rsx_command_buffer_guard();
	// the system callback (PS button / XMB, exit requests) must run every frame, also inside menus and
	// scenes that loop on their own and never return to main_loop
	ps3_platform::flip_phase("system callbacks");
	ps3_platform::update();
	ps3_platform::flip_phase("SDL_Flip (surface copy to the RSX, wait for the flip)");
	// where the time of a frame goes (summary in the log every 10 s): work between two flips, and the flip itself
	static unsigned long long last_flip_end = 0;
	const unsigned long long t_flip = ps3_platform::timebase();
	if (last_flip_end != 0) {
		ps3_platform::perf_note(ps3_platform::PERF_BUSY, t_flip - last_flip_end);
	}
	const int flip_result = SDL_Flip(screen);
	last_flip_end = ps3_platform::timebase();
	ps3_platform::perf_note(ps3_platform::PERF_FLIP, last_flip_end - t_flip);
	ps3_platform::perf_frame_end();
	ps3_platform::flip_phase(NULL);
	return flip_result;
#else
	return SDL_Flip(screen);
#endif
}

const char* SDLL_GetKeyName(int key)
{
	SDLKey keysym = (SDLKey)key;
	return SDL_GetKeyName(keysym);
}

const char *SDLL_JoystickName(int device_index)
{
	return SDL_JoystickName(device_index);
}

int SDLL_Init(Uint32 flags)
{
	return SDL_Init(flags);
}

void SDLL_Quit()
{
	SDL_Quit();
}

int SDLL_NumJoysticks()
{
	return SDL_NumJoysticks();
}

int SDLL_ShowCursor(int toggle)
{
	return SDL_ShowCursor(toggle);
}

int SDLL_putenv(const char *variable)
{
#ifdef PLAYSTATION2
	std::string var(variable);
	size_t pos = var.find('=');
	if (pos != std::string::npos) {
		std::string name = var.substr(0, pos);
		std::string val = var.substr(pos + 1);
		return setenv(name.c_str(), val.c_str(), 1);
	}
	return -1;
#else
	return SDL_putenv((char*)variable);
#endif
}

SDL_RWops *SDLL_RWFromFile(const char *file, const char *mode)
{
#ifdef PSP
	return psp_platform::rw_from_file(file, mode);
#else
	return SDL_RWFromFile(file, mode);
#endif
}

void SDLL_FreeSurface(SDL_Surface *surface)
{
	SDL_FreeSurface(surface);
}

void SDLL_MarkStaticSurface(SDL_Surface *surface)
{
	(void)surface; // only the SDL2 blit has a table of visible pixels
}

int SDLL_SetColorKey(SDL_Surface *surface, int flag, Uint32 key)
{
#ifdef PS3
	flag &= ~SDL_RLEACCEL; // no RLE on PS3 (see SDLL_DisplayFormat)
#endif
	return SDL_SetColorKey(surface, flag, key);
}

// back to a plain opaque colour-keyed surface (no RLE, no alpha blending), as it is when loaded
void SDLL_SetOpaqueColorKey(SDL_Surface *surface, Uint32 key)
{
	SDL_SetAlpha(surface, 0, 255);
	SDL_SetColorKey(surface, SDL_SRCCOLORKEY, key);
}

#ifdef PS3
// A blit with a constant surface alpha (and maybe a colour key) between two 16-bit surfaces of the same RGB565/RGB555 format: SDL's
// generic path unpacks, divides and repacks every channel of every pixel, which is slow on the PS3's PPU (a full-screen translucent
// layer took a stage from 60 to about 40 fps). graphic/fast_blend.h blends the three channels at once. Anything else (per-pixel alpha,
// other formats, no alpha, colour modulation, ...) returns false and goes through SDL as before.
static bool ps3_fast_alpha_blit(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
	if (src == NULL || dst == NULL || src == dst || dstrect == NULL) {
		return false;
	}
	const SDL_PixelFormat *sf = src->format;
	const SDL_PixelFormat *df = dst->format;
	if (sf->BitsPerPixel != 16 || df->BitsPerPixel != 16 || sf->Amask != 0 || df->Amask != 0
		|| sf->Rmask != df->Rmask || sf->Gmask != df->Gmask || sf->Bmask != df->Bmask) {
		return false;
	}
	const uint32_t mask = fast_blend::spread_mask(df->Rmask, df->Gmask, df->Bmask);
	if (mask == 0) {
		return false;
	}
	SDL_BlendMode blend_mode = SDL_BLENDMODE_NONE;
	Uint8 alpha = 255, r = 255, g = 255, b = 255;
	if (SDL_GetSurfaceBlendMode(src, &blend_mode) != 0 || blend_mode != SDL_BLENDMODE_BLEND
		|| SDL_GetSurfaceAlphaMod(src, &alpha) != 0 || alpha >= 255
		|| SDL_GetSurfaceColorMod(src, &r, &g, &b) != 0 || r != 255 || g != 255 || b != 255) {
		return false;
	}
	fast_blend::BlitArea area;
	if (fast_blend::clip_blit(src->w, src->h, srcrect != NULL, srcrect ? srcrect->x : 0, srcrect ? srcrect->y : 0,
							  srcrect ? srcrect->w : 0, srcrect ? srcrect->h : 0, dstrect->x, dstrect->y,
							  dst->clip_rect.x, dst->clip_rect.y, dst->clip_rect.w, dst->clip_rect.h, area) == false) {
		dstrect->w = 0;
		dstrect->h = 0;
		return true; // nothing visible: done, as SDL_BlitSurface would
	}
	Uint32 key32 = 0;
	const bool use_key = (SDL_GetColorKey(src, &key32) == 0);
	const uint32_t a5 = (uint32_t)alpha >> 3; // 0..31
	const bool opaque = alpha >= 248;         // 5-bit alpha cannot say "100 %"
	if (SDL_MUSTLOCK(src)) { SDL_LockSurface(src); }
	if (SDL_MUSTLOCK(dst)) { SDL_LockSurface(dst); }
	const unsigned long long t0 = ps3_platform::timebase();
	for (int y = 0; y < area.h; y++) {
		const uint16_t *s = (const uint16_t *)((const Uint8 *)src->pixels + (size_t)(area.sy + y) * src->pitch) + area.sx;
		uint16_t *d = (uint16_t *)((Uint8 *)dst->pixels + (size_t)(area.dy + y) * dst->pitch) + area.dx;
		if (opaque) {
			fast_blend::copy_row_keyed(d, s, area.w, use_key, (uint16_t)key32);
		} else if (a5 > 0) {
			fast_blend::blend_row(d, s, area.w, mask, a5, use_key, (uint16_t)key32);
		}
	}
	ps3_platform::perf_note_alpha_blit(ps3_platform::timebase() - t0);
	if (SDL_MUSTLOCK(dst)) { SDL_UnlockSurface(dst); }
	if (SDL_MUSTLOCK(src)) { SDL_UnlockSurface(src); }
	dstrect->x = (Sint16)area.dx;
	dstrect->y = (Sint16)area.dy;
	dstrect->w = (Uint16)area.w;
	dstrect->h = (Uint16)area.h;
	return true;
}
#endif

int SDLL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
#ifdef PS3
	if (ps3_fast_alpha_blit(src, srcrect, dst, dstrect) == true) {
		return 0;
	}
#endif
	return SDL_BlitSurface(src, srcrect, dst, dstrect);
}

SDL_Surface *SDLL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	return SDL_CreateRGBSurface(flags, width, height, depth, Rmask, Gmask, Bmask, Amask);
}

int SDLL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color)
{
	return SDL_FillRect(dst, dstrect, color);
}

int SDLL_LockSurface(SDL_Surface *surface)
{
	return SDL_LockSurface(surface);
}

void SDLL_UnlockSurface(SDL_Surface *surface)
{
	SDL_UnlockSurface(surface);
}

void SDLL_Delay(Uint32 ms)
{
#ifdef PS3
	sysUsleep(ms * 1000);
#else
	SDL_Delay(ms);
#endif
}

Uint32 SDLL_GetTicks()
{
	return SDL_GetTicks();
}

const char *SDLL_GetError()
{
	return SDL_GetError();
}

int SDLL_PollEvent(SDL_Event *event)
{
	return SDL_PollEvent(event);
}

void SDLL_PumpEvents()
{
	SDL_PumpEvents();
}

SDL_Joystick *SDLL_JoystickOpen(int device_index)
{
	return SDL_JoystickOpen(device_index);
}

void SDLL_JoystickClose(SDL_Joystick *joystick)
{
	SDL_JoystickClose(joystick);
}

int SDLL_JoystickEventState(int state)
{
	return SDL_JoystickEventState(state);
}

SDL_Surface *SDLL_IMG_Load_RW(SDL_RWops *src, int freesrc)
{
	return IMG_Load_RW(src, freesrc);
}

const char *SDLL_IMG_GetError()
{
	return IMG_GetError();
}

int SDLL_TTF_Init()
{
	return TTF_Init();
}

TTF_Font *SDLL_TTF_OpenFont(const char *file, int size)
{
	return TTF_OpenFont(file, size);
}

TTF_Font *SDLL_TTF_OpenFontRW(SDL_RWops *src, int freesrc, int size)
{
	return TTF_OpenFontRW(src, freesrc, size);
}

void SDLL_TTF_SetFontOutline(TTF_Font *font, int outline)
{
#ifndef DINGUX_LEGACY_SDL_TTF
	TTF_SetFontOutline(font, outline);
#else
	(void)font; (void)outline; // SDL_ttf 2.0.9 (A320 toolchain) has no outline support
#endif
}

SDL_Surface *SDLL_TTF_RenderUTF8_Solid(TTF_Font *font, const char *text, SDL_Color fg)
{
	return TTF_RenderUTF8_Solid(font, text, fg);
}

const char *SDLL_TTF_GetError()
{
	return TTF_GetError();
}

SDL_Surface *SDLL_zoomSurface(SDL_Surface *src, double zoomx, double zoomy, int smooth)
{
	return zoomSurface(src, zoomx, zoomy, smooth);
}

SDL_Surface *SDLL_rotozoomSurface(SDL_Surface *src, double angle, double zoom, int smooth)
{
	return rotozoomSurface(src, angle, zoom, smooth);
}

int SDLL_Mix_OpenAudio(int frequency, Uint16 format, int channels, int chunksize)
{
	return Mix_OpenAudio(frequency, format, channels, chunksize);
}

int SDLL_Mix_Volume(int channel, int volume)
{
	return Mix_Volume(channel, volume);
}

int SDLL_Mix_VolumeMusic(int volume)
{
	return Mix_VolumeMusic(volume);
}

int SDLL_Mix_PlayMusic(SoundMusic *music, int loops)
{
	return Mix_PlayMusic(music, loops);
}

int SDLL_Mix_PlayChannel(int channel, SoundChunk *chunk, int loops)
{
	return Mix_PlayChannel(channel, chunk, loops);
}

int SDLL_Mix_PlayChannelTimed(int channel, SoundChunk *chunk, int loops, int ticks)
{
	return Mix_PlayChannelTimed(channel, chunk, loops, ticks);
}

int SDLL_Mix_HaltChannel(int channel)
{
	return Mix_HaltChannel(channel);
}

int SDLL_Mix_Playing(int channel)
{
	return Mix_Playing(channel);
}

SoundChunk *SDLL_Mix_GetChunk(int channel)
{
	return Mix_GetChunk(channel);
}

int SDLL_Mix_HaltMusic()
{
	return Mix_HaltMusic();
}

SoundChunk *SDLL_Mix_LoadWAV(const char *file)
{
#ifdef PSP
	return psp_platform::load_wav(file);
#else
	return Mix_LoadWAV(file);
#endif
}

SoundMusic *SDLL_Mix_LoadMUS(const char *file)
{
#ifdef PSP
	return psp_platform::load_mus(file);
#else
	return Mix_LoadMUS(file);
#endif
}

void SDLL_Mix_FreeMusic(SoundMusic *music)
{
	Mix_FreeMusic(music);
}

void SDLL_Mix_FreeChunk(SoundChunk *chunk)
{
	Mix_FreeChunk(chunk);
}

void SDLL_Mix_CloseAudio()
{
	Mix_CloseAudio();
}

void SDLL_Mix_Quit()
{
#ifdef PLAYSTATION2
	// SDL_mixer 1.2 has no Mix_Quit(); Mix_CloseAudio() is the final cleanup.
#else
	Mix_Quit();
#endif
}

const char *SDLL_Mix_GetError()
{
	return Mix_GetError();
}

#endif

// =============================================
// SDL 1, 2 & 3
// =============================================
const char *SDLL_GetCompiledVersion()
{
	static char version[32];
#ifdef SDL3
	int compiled = SDL_GetVersion();
	snprintf(version, sizeof(version), "%d.%d.%d",
			 SDL_VERSIONNUM_MAJOR(compiled), SDL_VERSIONNUM_MINOR(compiled), SDL_VERSIONNUM_MICRO(compiled));
#else
	SDL_version compiled;
	SDL_VERSION(&compiled);
	snprintf(version, sizeof(version), "%d.%d.%d",
			 compiled.major, compiled.minor, compiled.patch);
#endif
	return version;
}

void SDLL_GetRGB(Uint32 pixel, SDL_Surface *surface, Uint8 *r, Uint8 *g, Uint8 *b)
{
#ifdef SDL3
	const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
	SDL_Palette *palette = SDL_GetSurfacePalette(surface);
	SDL_GetRGB(pixel, details, palette, r, g, b);
#else
	SDL_GetRGB(pixel, surface->format, r, g, b);
#endif
}

Uint32 SDLL_MapRGB(SDL_Surface *surface, Uint8 r, Uint8 g, Uint8 b)
{
#ifdef SDL3
	const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
	return SDL_MapRGBA(details, NULL, r, g, b, 255);
#else
	// SDL2 MapRGB sets A=0 on ARGB8888 → transparent fills → black Flip / invisible text.
	if (surface != NULL && surface->format != NULL && surface->format->Amask != 0) {
		return SDL_MapRGBA(surface->format, r, g, b, 255);
	}
	if (surface == NULL || surface->format == NULL) {
		return 0;
	}
	return SDL_MapRGB(surface->format, r, g, b);
#endif
}

Uint32 SDLL_MapRGBA(SDL_Surface *surface, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
#ifdef SDL3
	const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
	return SDL_MapRGBA(details, NULL, r, g, b, a);
#else
	return SDL_MapRGBA(surface->format, r, g, b, a);
#endif
}
