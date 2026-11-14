// Checks of ports/android/touch_layout.h on this machine: the buttons stay on the screen, never overlap each other, the size and spacing
// options do what they say, and odd screens / unknown default sizes still give a usable layout.
#include <cstdio>
#include "../../ports/android/touch_layout.h"

using namespace touch_layout;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static bool overlap(const Rect &a, const Rect &b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// the part of a button that sticks out of the screen must be small (the images have a transparent border)
static bool mostly_inside(const Rect &r, int sw, int sh)
{
    return r.x >= -r.w / 4 && r.y >= -r.h / 4 && r.x + r.w <= sw + r.w / 4 && r.y + r.h <= sh + r.h / 4;
}

int main()
{
    const int screens[][2] = {{800, 480}, {1280, 720}, {1920, 1080}, {2400, 1080}, {3200, 1440}, {1024, 768}, {640, 480}, {480, 320}};
    const int bases[][4] = {{0, 0, 0, 0}, {64, 64, 192, 192}, {120, 120, 360, 360}};
    int layouts = 0;
    for (const auto &sc : screens) {
        for (const auto &b : bases) {
            for (int size = 0; size < SIZE_LEVELS; size++) {
                for (int spacing = 0; spacing < SPACING_LEVELS; spacing++) {
                    Input in = {sc[0], sc[1], b[0], b[1], b[2], b[3], size, spacing};
                    Layout l;
                    CHECK(layout(in, l), "layout refused a valid input");
                    layouts++;
                    const Rect *grid[4] = {&l.a, &l.b, &l.x, &l.y};
                    for (int i = 0; i < 4; i++) {
                        CHECK(grid[i]->w == l.a.w && grid[i]->h == l.a.h && grid[i]->w > 0 && grid[i]->h > 0, "grid button size");
                        CHECK(mostly_inside(*grid[i], sc[0], sc[1]), "grid button %d off screen (%dx%d size %d spacing %d)", i, sc[0], sc[1], size, spacing);
                        for (int j = i + 1; j < 4; j++) {
                            CHECK(!overlap(*grid[i], *grid[j]), "buttons %d and %d overlap (%dx%d base %d size %d spacing %d)", i, j, sc[0], sc[1], b[0], size, spacing);
                        }
                    }
                    CHECK(mostly_inside(l.start, sc[0], sc[1]) && mostly_inside(l.r, sc[0], sc[1]), "start/R off screen");
                    CHECK(!overlap(l.start, l.r), "start and R overlap");
                    CHECK(l.dpad.w > 0 && l.dpad.h > 0 && l.dpad.y + l.dpad.h <= sc[1] + l.a.h / 2, "dpad out of the screen");
                    // the D-pad and the A/B/X/Y cluster must not touch on a screen of a normal shape (wider than 4:3)
                    if (sc[0] * 3 >= sc[1] * 4 * 1 && sc[0] >= 800) {
                        CHECK(!overlap(l.dpad, l.b) && !overlap(l.dpad, l.y), "dpad overlaps B/Y (%dx%d base %d size %d spacing %d)", sc[0], sc[1], b[0], size, spacing);
                    }
                }
            }
        }
    }
    // the options do what they say: bigger size -> bigger buttons; bigger spacing -> wider grid
    Input in = {1280, 720, 100, 100, 200, 200, SIZE_SMALL, SPACING_MEDIUM};
    Layout s, m, g;
    layout(in, s); in.size = SIZE_MEDIUM; layout(in, m); in.size = SIZE_BIG; layout(in, g);
    CHECK(s.a.w < m.a.w && m.a.w < g.a.w && s.dpad.w < m.dpad.w && m.dpad.w < g.dpad.w, "size option");
    CHECK(s.a.w == 100 && g.a.w == 140, "size factors 1.0 / 1.4 of the default button");
    Layout sp0, sp1, sp2;
    in.size = SIZE_MEDIUM;
    in.spacing = SPACING_SMALL; layout(in, sp0); in.spacing = SPACING_MEDIUM; layout(in, sp1); in.spacing = SPACING_BIG; layout(in, sp2);
    CHECK(sp0.a.x - sp0.b.x < sp1.a.x - sp1.b.x && sp1.a.x - sp1.b.x < sp2.a.x - sp2.b.x, "spacing option (horizontal)");
    CHECK(sp0.a.y - sp0.x.y < sp1.a.y - sp1.x.y && sp1.a.y - sp1.x.y < sp2.a.y - sp2.x.y, "spacing option (vertical)");
    CHECK(sp0.a.x - sp0.b.x > sp0.a.w, "even the smallest spacing leaves a gap");
    // A stays in the corner whatever the options are
    CHECK(sp0.a.x == sp2.a.x && sp0.a.y == sp2.a.y, "A moved with the spacing");
    // invalid input
    Layout keep = m;
    Input bad = {0, 480, 0, 0, 0, 0, 1, 1};
    CHECK(!layout(bad, keep), "zero width accepted");
    bad = {800, 480, 0, 0, 0, 0, 3, 1};
    CHECK(!layout(bad, keep), "size 3 accepted");
    bad = {800, 480, 0, 0, 0, 0, 1, -1};
    CHECK(!layout(bad, keep), "spacing -1 accepted");
    CHECK(keep.a.x == m.a.x && keep.a.y == m.a.y, "refused layout changed the output");
    // the 800x480 medium/medium layout with Pelya-like defaults, printed so a human can eyeball it
    Input demo = {800, 480, 60, 60, 180, 180, SIZE_MEDIUM, SPACING_MEDIUM};
    Layout d;
    layout(demo, d);
    printf("800x480 medium/medium: A(%d,%d) B(%d,%d) X(%d,%d) Y(%d,%d) size %dx%d  dpad(%d,%d %dx%d)  start(%d,%d) R(%d,%d)\n",
           d.a.x, d.a.y, d.b.x, d.b.y, d.x.x, d.x.y, d.y.x, d.y.y, d.a.w, d.a.h, d.dpad.x, d.dpad.y, d.dpad.w, d.dpad.h, d.start.x, d.start.y, d.r.x, d.r.y);
    printf("%d layouts checked, %d failures\n", layouts, failures);
    return failures == 0 ? 0 : 1;
}
