#ifndef GRAPHICSLIB_H
#define GRAPHICSLIB_H

#include <string>
#include <vector>
#include <map>
#include <climits>

#include "sdl_layer.h"

#include "defines.h"
#include "file/format/st_common.h"
#include "file/format.h"
#include "game_mediator.h"
#include "shareddata.h"

#define INTRO_STARS_NUMBER 10
#define ANIM_STARS_BIG_STEP 6
#define ANIM_STARS_STEP 4
#define ANIM_STARS_SMALL_STEP 2

// ****************************************************************************** //
// graphicsLib is a layer to handle graphics. for future ports that do not use    //
// SDL, you can clone this class and use other platform-specific methods          //
// ****************************************************************************** //

enum e_PRELOADED_IMAGES {
    PRELOADED_IMAGES_EXPLOSION_BUBBLE,
    PRELOADED_IMAGES_COUNT
};

enum e_flip_type {
    flip_type_horizontal,
    flip_type_vertical,
    flip_type_both
};

struct anim_tile_timer {
    unsigned long timer;                        // timer animation was last executed
    Uint8 frame_pos;                            // current frame animation is
    Uint8 max_frames;                           // maximum number of frames this anim-tile have
    int frames_delay[ANIM_TILE_MAX_FRAMES];     // the delay for each animation frame TBD
    anim_tile_timer(int frames_n, unsigned long time_set) {
        timer = time_set;
        frame_pos = 0;
        max_frames = frames_n;

        /// @TODO, set those times
        for (int i=0; i<ANIM_TILE_MAX_FRAMES; i++) {
            frames_delay[i] = 150;
        }
    }
};

struct st_spriteFrame {
    int delay; // time in milisseconds this frame will be shown /**< TODO */
    graphicsLib_gSurface frameSurface;
    st_spriteFrame() {
        //frameSurface.gSurface = NULL;
        delay = 20;
    }

    // copy constructor //
    st_spriteFrame (const st_spriteFrame& other)
    {
        if (other.frameSurface.get_surface() != NULL) {
            frameSurface = other.frameSurface;
        }
        delay = other.delay;
    }

    // assign copy constructor //
    st_spriteFrame& operator= (const st_spriteFrame& other)
    {
        setbuf(stdout, NULL);
        if (other.frameSurface.get_surface() != NULL) {
            frameSurface = other.frameSurface;
        }
        delay = other.delay;
        return *this;
    }

    void setDelay(int newDelay)
    {
        delay = newDelay;
    }
};



struct st_char_sprite_data {
    st_spriteFrame frames[CHAR_ANIM_DIRECTION_COUNT][ANIM_TYPE_COUNT][ANIM_FRAMES_COUNT];

    st_char_sprite_data() {
        for (int i=0; i<CHAR_ANIM_DIRECTION_COUNT; i++) {
            for (int j=0; j<ANIM_TYPE_COUNT; j++) {
                for (int k=0; k<ANIM_FRAMES_COUNT; k++) {
                    frames[i][j][k].frameSurface.set_surface(NULL);
                }
            }
        }
    }

    // --- queries on the frames (a frame exists when its surface was loaded) ---
    bool has_frame(int direction, int type, int pos) const {
        if (pos < 0 || pos >= ANIM_FRAMES_COUNT) {
            return false;
        }
        const graphicsLib_gSurface &surface = frames[direction][type][pos].frameSurface;
        return !(surface.width == 0 || surface.get_surface() == NULL);
    }
    int frames_count(int direction, int type) const { // number of frames from the first to the first missing one
        for (int i=0; i<ANIM_FRAMES_COUNT; i++) {
            if (has_frame(direction, type, i) == false) {
                return i;
            }
        }
        return ANIM_FRAMES_COUNT;
    }
    int frame_delay(int direction, int type, int pos) const { // how long the frame is shown (ms)
        return frames[direction][type][pos].delay;
    }

    // copy constructor //
    st_char_sprite_data (const st_char_sprite_data& other)
    {
        for (int i=0; i<CHAR_ANIM_DIRECTION_COUNT; i++) {
            for (int j=0; j<ANIM_TYPE_COUNT; j++) {
                for (int k=0; k<ANIM_FRAMES_COUNT; k++) {
                    frames[i][j][k] = other.frames[i][j][k];
                }
            }
        }
    }

    // assign copy constructor //
    st_char_sprite_data& operator= (const st_char_sprite_data& other)
    {
        for (int i=0; i<CHAR_ANIM_DIRECTION_COUNT; i++) {
            for (int j=0; j<ANIM_TYPE_COUNT; j++) {
                for (int k=0; k<ANIM_FRAMES_COUNT; k++) {
                    frames[i][j][k] = other.frames[i][j][k];
                }
            }
        }
        return *this;
    }
};


class graphicsLib
{
public:
    graphicsLib();
    ~graphicsLib();
    bool initGraphics();
    void set_window_icon();
    void update_screen_mode();
    void load_shared_graphics();
    void preload();
    void updateScreen();

    /**
     * @brief Mark the frame as needing redraw. Cheap and non-blocking.
     * Multiple subsystems can call this; the actual present will be
     * performed once by flush_redraw().
     */
    void request_redraw();

    /**
     * @brief Perform the actual redraw if one was requested or if force==true.
     * Calls updateScreen() internally and increments internal counters for
     * diagnostics.
     * @param force Force an immediate present even if no redraw was requested.
     */
    void flush_redraw(bool force = false);

    void loadTileset(std::string file);
    void placeTile(struct st_position, struct st_position, struct graphicsLib_gSurface*);
    void place_easymode_block_tile(st_position destiny, graphicsLib_gSurface &surface);
    void place_hardmode_block_tile(st_position destiny, graphicsLib_gSurface &surface);
    void place_anim_tile(int anim_tile_id, struct st_position pos_destiny, struct graphicsLib_gSurface* dest_surface);
    void update_anim_tiles_timers();
    void place_3rd_level_tile(int origin_x, int origin_y, int dest_x, int dest_y);
    void copy_gamescreen_area(st_rectangle origin_rectangle, st_position pos, graphicsLib_gSurface *surfaceDestiny);
    void copyArea(struct st_rectangle rect, struct st_position, struct graphicsLib_gSurface*, struct graphicsLib_gSurface*);
    void copyArea(struct st_position, struct graphicsLib_gSurface*, struct graphicsLib_gSurface*); // overload, use the whole width and height of given image
    void copyAreaWithAdjust(struct st_position, struct graphicsLib_gSurface*, struct graphicsLib_gSurface*); // overload, use the whole width and height of given image
    // Whole image with a colour key and a constant alpha (0..255) over a 16-bit surface, in integer code (graphic/fast_blend.h).
    // Only the PS3 build does it; false = not handled (other platforms, other pixel formats): use copyAreaWithAdjust then.
    bool blit_alpha_colorkey_fast(struct graphicsLib_gSurface *src, struct st_position pos, struct graphicsLib_gSurface *dst, int alpha);
    void copyAreaWithAdjustAndAnimFrame(struct st_position, struct graphicsLib_gSurface*, struct graphicsLib_gSurface*, int frame); // overload, use the whole width and height of given image
    void surfaceFromFile(const std::string&, graphicsLib_gSurface *);
    void showSurface(struct graphicsLib_gSurface*);
    void showSurfaceRegion(struct graphicsLib_gSurface*, const struct st_rectangle origin_rectangle);
    void showSurfaceRegionAt(struct graphicsLib_gSurface* surfaceOrigin, const struct st_rectangle origin_rectangle, struct st_position pos_destiny);
    void showSurfacePortion(struct graphicsLib_gSurface* surfaceOrigin, const struct st_rectangle origin_rect, struct st_rectangle destiny_rect);
    void showSurfaceAt(struct graphicsLib_gSurface*, struct st_position, bool fix_colors);
    void show_white_surface_at(struct graphicsLib_gSurface*, struct st_position);
    void drop_unused_colorkey(struct graphicsLib_gSurface* gSurface);
    void initSurface(struct st_size, graphicsLib_gSurface *);

    void clear_surface(struct graphicsLib_gSurface&surface);

    void set_surface_alpha(int alpha, graphicsLib_gSurface &surface);
    void set_surface_alpha(int alpha, graphicsLib_gSurface *surface);

    void set_surface_alpha_nocolorkey(int alpha, graphicsLib_gSurface &surface);
    void set_surface_alpha_colorkey_no_rle(int alpha, graphicsLib_gSurface &surface); // small images with colorkey + alpha, without RLE (see the .cpp)

    struct graphicsLib_gSurface surfaceFromRegion(struct st_rectangle, struct graphicsLib_gSurface&);
    void blank_screen();
    void blank_screen(int r, int g, int b);
    void blank_surface(struct graphicsLib_gSurface& surface);

    std::string utf8_substr2(const std::string &str,int start, int length=INT_MAX);

    int draw_progressive_text(short int x, short int y, const std::string &text, bool interrupt);
    int draw_progressive_text(short int x, short int y, const std::string &text, bool interrupt, int delay);
    void draw_text(short int x, short int y, const std::string &text);
    void draw_text(short int x, short int y, const std::string &text, st_color color);
    void draw_text(short int x, short int y, const std::string &text, struct graphicsLib_gSurface& surface);

    void draw_error_text(const std::string &text);

    void draw_centered_text(short int y, const std::string &text, st_color font_color);
    void draw_centered_text(short int y, const std::string &text);
    void draw_centered_text(short int y, const std::string &text, struct graphicsLib_gSurface& surface, st_color temp_font_color);


    Uint8 getColorNumber(Uint8 r, Uint8 g, Uint8 b);
    void drawCursor(st_position);
    void eraseCursor(st_position);
    void eraseCursorWithBG(int pick_n, st_position dest);
    void blink_screen(Uint8 r, Uint8 g, Uint8 b);
    void blink_surface_into_screen(struct graphicsLib_gSurface &surface);
    void load_icons();
    void draw_weapon_icon(short, st_position menu_pos, bool active);
    void draw_small_weapon_icon_at(short weapon_n, st_position pos, bool active);
    void draw_small_weapon_icon(short wpn_n, st_position pos, bool active);
    void draw_weapon_tooltip_icon(short weapon_n, st_position position, bool disabled);
    void draw_weapon_changed_tooltip(short weapon_n);
    void draw_menu_item(int x_pos);
    void erase_menu_item(int x_pos);
    void draw_item_icon(enum ITEM_ICONS_ENUM, st_position pos);
    //void draw_weapon_menu_bg_old(short selected_weapon);

    void clear_area(short int x, short int y, short int w, short int h, short int r, short int g, short int b);

    void clear_area_alpha(short int x, short int y, short int w, short int h);

    void clear_area_no_adjust(short int x, short int y, short int w, short int h, short int r, short int g, short int b);
    void blank_area(short int x, short int y, short int w, short int h);
    void blank_area(short int x, short int y, short int w, short int h, struct graphicsLib_gSurface& surface);
    void draw_rectangle(st_rectangle area, int r, int g, int b, int alpha);
    void clear_surface_area(short int x, short int y, short int w, short int h, short int r, short int g, short int b, struct graphicsLib_gSurface& surface) const;
    void clear_surface_area_no_adjust(short int x, short int y, short int w, short int h, short int r, short int g, short int b, struct graphicsLib_gSurface& surface) const;
    void show_config_bg();
    void show_got_weapon_bg();
    void show_config_bg_animation();
    void draw_weapon_cursor(st_position old_pos, short hp, short player_n, short max_hp);
    void show_dialog(Uint8 position);
    void show_dialog_button(Uint8 position);
    void place_face(std::string face_file, st_position pos);
    st_position get_dialog_pos() const;
    void change_surface_color(Sint8 colorkey_n, st_color new_color, struct graphicsLib_gSurface* surface);
    void show_btn_a(st_position btn_pos);
    void set_screen_adjust(st_position adjust);
    void stop_stars_animation();
    void start_stars_animation();
    void wait_and_update_screen(int period);    // keep updating screen for a given period (ms)
    st_position get_config_menu_pos() const;
    st_size get_config_menu_size();
    void draw_horizontal_hp_bar(short int y_adjust, short int right, short int hp, short int player_n, short max_hp);
    void draw_explosion(st_position pos);
    void show_debug_msg(std::string msg);
    void draw_path(st_position initial_point, st_position final_point, short duration);
    void flip_image(const graphicsLib_gSurface &original, graphicsLib_gSurface &res, e_flip_type flip_mode);
    void set_spriteframe_surface(st_spriteFrame *frame, const graphicsLib_gSurface &newSurface);
    void place_water_tile(st_position dest);

    void zoom_image(st_position dest, const graphicsLib_gSurface &picture, int smooth);
    SDL_Surface *zoom_screen(int scale, SDL_Surface *origin);
    void rotate_image(graphicsLib_gSurface& picture, double angle);
    void rotated_from_image(graphicsLib_gSurface *picture, graphicsLib_gSurface& dest, double angle);
    graphicsLib_gSurface* get_preloaded_image(e_PRELOADED_IMAGES image_n);

    void copy_picker_bg(int x, int y, int w, int h);
    void restore_picker_bg(int x, int y, int w, int h, int dest_x, int dest_y);
    void set_window_title(std::string name);

private:
    void copySDLArea(struct st_rectangle, struct st_position, SDL_Surface*, SDL_Surface*, bool fix_colors);
    void copySDLPortion(struct st_rectangle, struct st_rectangle, SDL_Surface*, SDL_Surface*);
    SDL_Surface *SDLSurfaceFromFile(const std::string& filename);
    void scale2x(SDL_Surface *src, SDL_Surface *dst, bool smooth_scale, int scale) const;
    void draw_horizontal_hp_bar(st_position pos, short int hp, short int player_n, short max_hp);
    void draw_star(short int x, short int y, int size);
    void erase_star(short int x, short int y, int size);
    void preload_faces() const;
    void unload_faces() const;
    void init_stars();
    void anim_stars();
    void set_video_mode();
    void preload_images();
    void preload_anim_tiles();
    void render_text(short int x, short int y, const std::string &text, st_color color, bool centered);




public:
    int RES_DIFF_W;
    int RES_DIFF_H;
    struct graphicsLib_gSurface gameScreen;
    st_position big_star_list[INTRO_STARS_NUMBER/2];
    st_position star_list[INTRO_STARS_NUMBER];
    st_position small_star_list[INTRO_STARS_NUMBER];

	// graphics used in several places
    graphicsLib_gSurface small_explosion;
    std::vector<st_surface_with_direction> projectile_surface;
    //std::vector<graphicsLib_gSurface> projectile_surface;
    graphicsLib_gSurface bomb_explosion_surface;
    graphicsLib_gSurface e_tank[2];
    graphicsLib_gSurface w_tank[2];
    graphicsLib_gSurface s_tank[2];
    graphicsLib_gSurface energy_balancer;

    graphicsLib_gSurface explosion32;
    graphicsLib_gSurface explosion16;
    graphicsLib_gSurface explosion_player_death;
    graphicsLib_gSurface dash_dust;
    graphicsLib_gSurface water_splash;

    graphicsLib_gSurface armor_icon_arms;
    graphicsLib_gSurface armor_icon_body;
    graphicsLib_gSurface armor_icon_legs;

    // character graphics list map, used in order to avoid duplication of graphics
    std::map<std::string, st_char_sprite_data> character_graphics_list;
    unsigned int character_graphics_generation = 1;                    // changes whenever an entry of character_graphics_list is added or erased (characters cache a pointer to their entry)
    std::map<std::string, graphicsLib_gSurface> character_graphics_background_list;
    std::map<std::string, graphicsLib_gSurface> character_graphics_background_list_left;

    // Static method to safely quit SDL (prevents multiple calls and destroyed mutex crashes)
    static void safe_sdl_quit();

private:
    std::vector<struct anim_tile_timer> ANIM_TILES_TIMERS;

	// TODO: free those pointers
    TTF_Font *font;
    TTF_Font *lowercase_font;
    TTF_Font *outline_font;
    TTF_Font *error_font = NULL;

    SDL_Surface *game_screen;									// we do not put this into a graphicsLib_gSurface because this is meant to be used only internally
    SDL_Surface *game_screen_scaled;
    SDL_Surface *tileset;										// we do not put this into a graphicsLib_gSurface because this is meant to be used only internally
    SDL_Surface *water_tile;                                    // transparent blue surface used for water effect

    std::map<std::string, graphicsLib_gSurface> FACES_SURFACES;
    std::vector<struct graphicsLib_gSurface> ANIM_TILES_SURFACES;   // hold animated-tiles surface
    std::vector<struct graphicsLib_gSurface> faces;				// faces for players and npcs
    std::vector<struct graphicsLib_gSurface> weapon_icons;		// weapon icons, used in menu and energy bars
    std::vector<struct graphicsLib_gSurface> small_weapon_icons;		// weapon icons, used in menu and energy bars
    std::vector<struct graphicsLib_gSurface> small_weapon_icons_disabled;		// weapon icons, used in menu and energy bars

    struct graphicsLib_gSurface config_menu;
    struct graphicsLib_gSurface got_weapon_background;
    struct graphicsLib_gSurface dialog_surface;
    struct graphicsLib_gSurface _btn_a_surface;
    struct graphicsLib_gSurface _easymode_block;
    struct graphicsLib_gSurface _hardmode_block;
    struct graphicsLib_gSurface _weapn_tooltip_bg;

    st_position _dialog_pos;
    st_position _config_menu_pos;

    unsigned int stars_timer;

    st_position _screen_adjust;

  
    bool _show_stars;

    unsigned int _explosion_animation_timer;
    int _explosion_animation_pos;
    int _debug_msg_pos;
    st_position _screen_resolution_adjust;
    Uint8 _video_filter;                                     // copy from game_options, so graphlib isn't affected when the option is changed while game running
    long _timer;
    st_color color_keys[3];                                 // holds the 3 color-keys we use for changing colors


    struct graphicsLib_gSurface _screen_border;

    graphicsLib_gSurface preloaded_images[PRELOADED_IMAGES_COUNT];

    int scale_int = 1;
    int scale_adjust_x = 0;

    graphicsLib_gSurface picker_bg;


private:
    // Deferred-draw state
    bool redraw_requested = false;           // whether a redraw was requested this frame
    unsigned long present_counter = 0;       // number of actual presents performed
    unsigned long request_counter = 0;       // number of request_redraw calls

    static bool sdl_initialized;
};

#endif // GRAPHICSLIB_H
