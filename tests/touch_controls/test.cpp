// Tests of the on-screen touch controls (ports/android/touch_controls.*): the layout (numbers worked out by hand from the formulas of the
// SDL 1.2 overlay), the finger tracking and two pictures of the controls drawn on a 2400x1080 screen (touch_off.bmp, touch_pressed.bmp).
#include "../../ports/android/touch_controls.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static SDL_Event finger(Uint32 type, int id, int px, int py, int W, int H)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    e.tfinger.fingerId = id;
    e.tfinger.x = (float)px / W;
    e.tfinger.y = (float)py / H;
    return e;
}

static void expect_rect(const touch::Rect &r, int x, int y, int w, int h, const char *what)
{
    if (r.x != x || r.y != y || r.w != w || r.h != h) {
        printf("FAIL %s: got %d,%d %dx%d expected %d,%d %dx%d\n", what, r.x, r.y, r.w, r.h, x, y, w, h);
        failures++;
    }
}

// A 2400x1080 screen with the 4:3 game picture in the middle (a flat stand-in), the controls drawn on it with the given options.
static SDL_Surface *render_screen(int W, int H, int size, int spacing, bool visible, bool pressed, bool with_controls = true)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 20, 24, 40));
    SDL_Rect game = { (W - H * 4 / 3) / 2, 0, H * 4 / 3, H };
    SDL_FillRect(s, &game, SDL_MapRGB(s->format, 70, 110, 160));
    SDL_Rect floor = { game.x, H * 3 / 4, game.w, H / 4 };
    SDL_FillRect(s, &floor, SDL_MapRGB(s->format, 90, 70, 50));
    if (!with_controls) {
        return s;
    }
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
    if (r == NULL) {
        SDL_FreeSurface(s);
        return NULL;
    }
    touch::controls c;
    c.set_screen(W, H);
    c.set_options(size, spacing);
    c.set_visible(visible);
    if (pressed) {
        const touch::Layout &L = c.layout();
        c.handle_event(finger(SDL_FINGERDOWN, 1, L.hit[touch::CTRL_DPAD].x + L.hit[touch::CTRL_DPAD].w / 2 + 250, L.hit[touch::CTRL_DPAD].y + L.hit[touch::CTRL_DPAD].h / 2 - 150, W, H));
        c.handle_event(finger(SDL_FINGERDOWN, 2, L.draw[touch::CTRL_JUMP].x + 10, L.draw[touch::CTRL_JUMP].y + 10, W, H));
    }
    c.draw(r);
    SDL_RenderPresent(r);
    SDL_DestroyRenderer(r);
    return s;
}

static bool same_picture(SDL_Surface *a, SDL_Surface *b)
{
    return a->w == b->w && a->h == b->h && memcmp(a->pixels, b->pixels, (size_t)a->pitch * a->h) == 0;
}

int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : ".";
    using namespace touch;

    // --- layout, 2400x1080, medium, spacing 1: s = 1080*7/8/3 = 315, button 378, spacer 75, D-pad 756
    {
        Layout L = compute_layout(2400, 1080, 1, 1);
        expect_rect(L.hit[CTRL_START], -75, -75, 378, 378, "start");
        expect_rect(L.hit[CTRL_DPAD], -189, 474, 756, 756, "dpad");
        expect_rect(L.hit[CTRL_R], 2022, -75, 378, 378, "R");
        expect_rect(L.hit[CTRL_JUMP], 2022, 777, 378, 378, "jump");
        expect_rect(L.hit[CTRL_ATTACK], 1707, 777, 378, 378, "attack");
        expect_rect(L.hit[CTRL_SHIELD], 2022, 462, 378, 378, "shield");
        expect_rect(L.hit[CTRL_DASH], 1707, 462, 378, 378, "dash");
        expect_rect(L.draw[CTRL_JUMP], 2136, 891, 151, 151, "jump drawn (40 %)");
        expect_rect(L.dpad_extended, -567, 96, 1512, 1512, "dpad extended");
    }
    // --- sizes and spacing: small = 1.0, big = 1.4; spacing 0 = 0.8, 2 = 1.2 of the small button size (315): the distance between the buttons
    {
        Layout small = compute_layout(2400, 1080, 0, 1);
        CHECK(small.hit[CTRL_JUMP].w == 315);
        Layout big = compute_layout(2400, 1080, 2, 1);
        CHECK(big.hit[CTRL_JUMP].w == 441);
        Layout tight = compute_layout(2400, 1080, 1, 0), wide = compute_layout(2400, 1080, 1, 2);
        CHECK(tight.hit[CTRL_JUMP].x - tight.hit[CTRL_ATTACK].x == (int)(315 * 0.8));
        CHECK(wide.hit[CTRL_JUMP].x - wide.hit[CTRL_ATTACK].x == (int)(315 * 1.2));
        CHECK(compute_layout(2400, 1080, 7, 9).hit[CTRL_JUMP].w == 378); // out of range = medium, spacing 1
        // the distance between the buttons depends on the spacing only, not on the size
        for (int spacing = 0; spacing < 4; spacing++) {
            const int expected = (int)(315 * (spacing == 0 ? 0.8 : spacing == 1 ? 1.0 : spacing == 2 ? 1.2 : 1.4));
            for (int size = 0; size < 3; size++) {
                Layout L = compute_layout(2400, 1080, size, spacing);
                CHECK(L.hit[CTRL_JUMP].x - L.hit[CTRL_ATTACK].x == expected);
                CHECK(L.hit[CTRL_JUMP].y - L.hit[CTRL_SHIELD].y == expected);
                CHECK(L.hit[CTRL_ATTACK].x == L.hit[CTRL_DASH].x && L.hit[CTRL_SHIELD].y == L.hit[CTRL_DASH].y);
            }
        }
        // where the touch areas overlap (big size, small spacing) a finger on the middle of a button presses that button
        {
            controls c;
            c.set_screen(2400, 1080);
            c.set_options(2, 0);
            const Layout &L = c.layout();
            const Control buttons[4] = { CTRL_JUMP, CTRL_ATTACK, CTRL_SHIELD, CTRL_DASH };
            const Output outs[4] = { OUT_JUMP, OUT_ATTACK, OUT_SHIELD, OUT_DASH };
            for (int i = 0; i < 4; i++) {
                const Rect &d = L.draw[buttons[i]];
                c.release_all();
                c.handle_event(finger(SDL_FINGERDOWN, 1, d.x + d.w / 2, d.y + d.h / 2, 2400, 1080));
                for (int j = 0; j < 4; j++) {
                    CHECK(c.output(outs[j]) == (i == j));
                }
            }
        }
    }
    // --- the right side holds the buttons, the left side the D-pad: on any wide screen
    {
        Layout L = compute_layout(1920, 1080, 1, 1);
        CHECK(L.hit[CTRL_JUMP].x + L.hit[CTRL_JUMP].w == 1920);
        CHECK(L.hit[CTRL_DPAD].x < 0 && L.hit[CTRL_DPAD].x + L.hit[CTRL_DPAD].w < 960);
        CHECK(L.hit[CTRL_ATTACK].x > 960);
    }

    // --- fingers
    const int W = 2400, H = 1080;
    {
        controls c;
        c.set_screen(W, H);
        c.set_options(1, 1);
        const Layout &L = c.layout();
        const int jx = L.draw[CTRL_JUMP].x + L.draw[CTRL_JUMP].w / 2, jy = L.draw[CTRL_JUMP].y + L.draw[CTRL_JUMP].h / 2;
        const int dx = L.hit[CTRL_DPAD].x + L.hit[CTRL_DPAD].w / 2, dy = L.hit[CTRL_DPAD].y + L.hit[CTRL_DPAD].h / 2;

        // jump down / up
        CHECK(c.handle_event(finger(SDL_FINGERDOWN, 1, jx, jy, W, H)));
        CHECK(c.output(OUT_JUMP) && !c.output(OUT_ATTACK));
        std::vector<Change> ch = c.take_changes();
        CHECK(ch.size() == 1 && ch[0].output == OUT_JUMP && ch[0].down);
        CHECK(!c.handle_event(finger(SDL_FINGERMOTION, 1, jx + 2, jy + 2, W, H))); // nothing changed
        CHECK(c.handle_event(finger(SDL_FINGERUP, 1, jx, jy, W, H)));
        CHECK(!c.output(OUT_JUMP));
        c.take_changes();

        // two fingers at the same time: D-pad right and jump
        CHECK(c.handle_event(finger(SDL_FINGERDOWN, 1, dx + 200, dy, W, H)));
        CHECK(c.output(OUT_RIGHT) && !c.output(OUT_LEFT) && !c.output(OUT_UP) && !c.output(OUT_DOWN));
        CHECK(c.handle_event(finger(SDL_FINGERDOWN, 2, jx, jy, W, H)));
        CHECK(c.output(OUT_RIGHT) && c.output(OUT_JUMP));
        // the D-pad finger slides to the up-right diagonal, then far outside the D-pad (extended area): still steering
        CHECK(c.handle_event(finger(SDL_FINGERMOTION, 1, dx + 200, dy - 200, W, H)));
        CHECK(c.output(OUT_RIGHT) && c.output(OUT_UP));
        CHECK(c.handle_event(finger(SDL_FINGERMOTION, 1, dx + 900, dy - 40, W, H)));
        CHECK(c.output(OUT_RIGHT) && !c.output(OUT_UP) && c.output(OUT_JUMP));
        // dead zone
        CHECK(c.handle_event(finger(SDL_FINGERMOTION, 1, dx + 10, dy + 10, W, H)));
        CHECK(!c.output(OUT_RIGHT) && !c.output(OUT_DOWN) && !c.output(OUT_LEFT) && !c.output(OUT_UP));
        // left and down
        c.handle_event(finger(SDL_FINGERMOTION, 1, dx - 150, dy + 150, W, H));
        CHECK(c.output(OUT_LEFT) && c.output(OUT_DOWN));
        c.handle_event(finger(SDL_FINGERMOTION, 1, dx - 10, dy + 200, W, H)); // nearly straight down
        CHECK(c.output(OUT_DOWN) && !c.output(OUT_LEFT));

        // release_all (app to the background)
        c.take_changes();
        c.release_all();
        CHECK(!c.output(OUT_JUMP) && !c.output(OUT_DOWN));
        CHECK(c.take_changes().size() == 2);

        // a finger sliding from jump onto attack: jump up, attack down; sliding out of every button: both up
        c.handle_event(finger(SDL_FINGERDOWN, 3, jx, jy, W, H));
        const int ax = L.draw[CTRL_ATTACK].x + L.draw[CTRL_ATTACK].w / 2, ay = L.draw[CTRL_ATTACK].y + L.draw[CTRL_ATTACK].h / 2;
        c.handle_event(finger(SDL_FINGERMOTION, 3, ax, ay, W, H));
        CHECK(c.output(OUT_ATTACK) && !c.output(OUT_JUMP));
        c.handle_event(finger(SDL_FINGERMOTION, 3, W / 2, H / 2, W, H));
        CHECK(!c.output(OUT_ATTACK) && !c.output(OUT_JUMP));
        c.handle_event(finger(SDL_FINGERUP, 3, W / 2, H / 2, W, H));

        // a finger that starts in the middle of the screen and slides into the D-pad does not steer it
        c.handle_event(finger(SDL_FINGERDOWN, 4, W / 2, H / 2, W, H));
        c.handle_event(finger(SDL_FINGERMOTION, 4, dx + 200, dy, W, H));
        CHECK(!c.output(OUT_RIGHT));
        c.handle_event(finger(SDL_FINGERUP, 4, dx, dy, W, H));

        // start (top left) and R (top right); a window of another size moves everything
        c.handle_event(finger(SDL_FINGERDOWN, 5, 20, 20, W, H));
        CHECK(c.output(OUT_START));
        c.handle_event(finger(SDL_FINGERUP, 5, 20, 20, W, H));
        c.handle_event(finger(SDL_FINGERDOWN, 6, W - 20, 20, W, H));
        CHECK(c.output(OUT_R));
        c.handle_event(finger(SDL_FINGERUP, 6, W - 20, 20, W, H));
        CHECK(!c.output(OUT_START) && !c.output(OUT_R));
        c.set_screen(1280, 720);
        CHECK(c.layout().hit[CTRL_JUMP].x + c.layout().hit[CTRL_JUMP].w == 1280);
        // keyboard events are not touch events
        SDL_Event k;
        SDL_zero(k);
        k.type = SDL_KEYDOWN;
        CHECK(!c.handle_event(k));
    }

    // --- pictures
    setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    for (int pass = 0; pass < 2; pass++) {
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 20, 24, 40));
        SDL_Rect game = { (W - H * 4 / 3) / 2, 0, H * 4 / 3, H }; // the 4:3 game picture in the middle
        SDL_FillRect(s, &game, SDL_MapRGB(s->format, 70, 110, 160));
        SDL_Rect floor = { game.x, H * 3 / 4, game.w, H / 4 };
        SDL_FillRect(s, &floor, SDL_MapRGB(s->format, 90, 70, 50));
        SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
        if (r == NULL) {
            printf("no software renderer: %s\n", SDL_GetError());
            return 1;
        }
        controls c;
        c.set_screen(W, H);
        c.set_options(1, 1);
        if (pass == 1) {
            const Layout &L = c.layout();
            c.handle_event(finger(SDL_FINGERDOWN, 1, L.hit[CTRL_DPAD].x + L.hit[CTRL_DPAD].w / 2 + 250, L.hit[CTRL_DPAD].y + L.hit[CTRL_DPAD].h / 2 - 150, W, H));
            c.handle_event(finger(SDL_FINGERDOWN, 2, L.draw[CTRL_JUMP].x + 10, L.draw[CTRL_JUMP].y + 10, W, H));
            c.handle_event(finger(SDL_FINGERDOWN, 3, L.draw[CTRL_DASH].x + 10, L.draw[CTRL_DASH].y + 10, W, H));
        }
        c.draw(r);
        SDL_RenderPresent(r);
        char name[512];
        snprintf(name, sizeof(name), "%s/%s", outdir, pass == 0 ? "touch_off.bmp" : "touch_pressed.bmp");
        SDL_SaveBMP(s, name);
        SDL_DestroyRenderer(r);
        SDL_FreeSurface(s);
    }
    // --- every size and spacing the game menu offers (3 x 3), and the controls hidden: pictures in $outdir/sizes_and_spacing
    {
        const char *level_name[3] = { "small", "medium", "big" };
        char dir[512];
        snprintf(dir, sizeof(dir), "%s/sizes_and_spacing", outdir);
        std::string mk = std::string("mkdir -p '") + dir + "'";
        if (system(mk.c_str()) != 0) {
            printf("cannot create %s\n", dir);
            return 1;
        }
        SDL_Surface *plain = render_screen(W, H, 1, 1, true, false, false);          // the game picture without controls
        SDL_Surface *all[3][3];
        for (int size = 0; size < 3; size++) {
            for (int spacing = 0; spacing < 3; spacing++) {
                all[size][spacing] = render_screen(W, H, size, spacing, true, false);
                CHECK(all[size][spacing] != NULL);
                if (all[size][spacing] == NULL) {
                    continue;
                }
                CHECK(!same_picture(all[size][spacing], plain));                      // visible controls change the picture
                char name[600];
                snprintf(name, sizeof(name), "%s/size_%s_spacing_%s.bmp", dir, level_name[size], level_name[spacing]);
                SDL_SaveBMP(all[size][spacing], name);
            }
        }
        // each size and each spacing gives a picture of its own
        for (int a = 0; a < 9; a++) {
            for (int b = a + 1; b < 9; b++) {
                CHECK(!same_picture(all[a / 3][a % 3], all[b / 3][b % 3]));
            }
        }
        // hidden: not drawn at all (the picture is the plain game picture), in any size and spacing, also with fingers down
        for (int size = 0; size < 3; size++) {
            for (int spacing = 0; spacing < 3; spacing++) {
                SDL_Surface *hidden = render_screen(W, H, size, spacing, false, true);
                CHECK(hidden != NULL && same_picture(hidden, plain));
                if (hidden != NULL) {
                    if (size == 1 && spacing == 1) {
                        char name[600];
                        snprintf(name, sizeof(name), "%s/hidden.bmp", dir);
                        SDL_SaveBMP(hidden, name);
                    }
                    SDL_FreeSurface(hidden);
                }
            }
        }
        // hide and show again on the same controls, as the game menu does (set_touch_controls_visible)
        {
            SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
            controls c;
            c.set_screen(W, H);
            c.set_options(1, 1);
            for (int round = 0; round < 3; round++) {
                const bool visible = (round != 1);
                c.set_visible(visible);
                SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 20, 24, 40));
                c.draw(r);
                SDL_RenderPresent(r);
                SDL_Surface *blank = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
                SDL_FillRect(blank, NULL, SDL_MapRGB(blank->format, 20, 24, 40));
                CHECK(same_picture(s, blank) == !visible);
                SDL_FreeSurface(blank);
            }
            SDL_DestroyRenderer(r);
            SDL_FreeSurface(s);
        }
        // hidden controls still work: a finger on jump and on the D-pad reaches the game
        {
            controls c;
            c.set_screen(W, H);
            c.set_visible(false);
            const Layout &L = c.layout();
            CHECK(c.handle_event(finger(SDL_FINGERDOWN, 1, L.draw[CTRL_JUMP].x + 10, L.draw[CTRL_JUMP].y + 10, W, H)));
            CHECK(c.output(OUT_JUMP));
            CHECK(c.handle_event(finger(SDL_FINGERDOWN, 2, L.hit[CTRL_DPAD].x + L.hit[CTRL_DPAD].w - 40, L.hit[CTRL_DPAD].y + L.hit[CTRL_DPAD].h / 2, W, H)));
            CHECK(c.output(OUT_RIGHT));
        }
        for (int size = 0; size < 3; size++) {
            for (int spacing = 0; spacing < 3; spacing++) {
                SDL_FreeSurface(all[size][spacing]);
            }
        }
        SDL_FreeSurface(plain);
    }
    SDL_Quit();

    if (failures == 0) {
        printf("touch controls: all checks passed\n");
        return 0;
    }
    printf("touch controls: %d checks FAILED\n", failures);
    return 1;
}
