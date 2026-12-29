#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "console_sound.h"
#include "consoles.h"
#include "costumes.h"
#include "courts.h"
#include "enhance.h"
#include "input.h"
#include "match.h"
#include "sprites.h"

const char *enhance_what = "";
int enhance_use[3] = {1, 1, 1};
static int ready;

uint32_t *enhance_screen(const char *name) { return load_screen(name); }

static void plain_picture(uint32_t *out, const uint8_t *screen) {
    int x, y;
    read_palette();
    for (y = 0; y < ENH_H; y++) {
        const uint8_t *line = screen + y / ENH_PER_DOS_LINE * SCREEN_W;
        for (x = 0; x < SCREEN_W; x++) *out++ = palette_now[line[x]];
    }
}

/* The background: the first of these that knows what is on the screen. */
static int whole_picture(uint32_t *out, const uint8_t *screen) {
    enhance_what = "";
    if (!consoles_there() || !enhance_use[USE_PICTURES] || vga_mode != 0x13) return 0;
    read_palette();
    if (movie_playing >= 0) return video_picture(out, screen);
    if (credits_picture(out)) {
        enhance_what = "credits";
        return 1;
    }
    return race_picture(out, screen) || loading_picture(out, screen) || trophy_room_picture(out, screen) ||
           background_picture(out, screen) || title_card_picture(out, screen) || room_picture(out, screen);
}

static int picture_with_controllers(uint32_t *out, const uint8_t *screen) {
    static uint8_t without[SCREEN_PIXELS];
    const char *what;
    if (!controllers_wanted() || vga_mode != 0x13 || movie_playing >= 0 || !controllers_lift(screen, without))
        return whole_picture(out, screen);
    if (!whole_picture(out, without)) plain_picture(out, without);
    what = enhance_what;
    controllers_put(out);
    enhance_what = what;
    return 1;
}

static int picture_with_marks(uint32_t *out, const uint8_t *screen) {
    static uint8_t without[SCREEN_PIXELS];
    const Canvas canvas = {out, ENH_W, ENH_PER_DOS_LINE, screen, palette_now};
    if (!shoot_out_lift(screen, without)) return picture_with_controllers(out, screen);
    if (!whole_picture(out, without)) plain_picture(out, without);
    shoot_out_put(&canvas);
    return 1;
}

int enhance_picture(uint32_t *out) {
    const uint8_t *screen = M + VGA_BASE;
    const int pictures = enhance_use[USE_PICTURES], in_colours = vga_mode == 0x13 && movie_playing < 0;
    const Canvas canvas = {out, ENH_W, ENH_PER_DOS_LINE, screen, palette_now};
    int done, small, letters, locker, pads;
    if (ready && in_colours && (main_menu_picture(out) || pause_picture(out, screen))) return 1;
    done = picture_with_marks(out, screen);
    if (!ready || !in_colours) return done;

    /* what the game drew on it */
    small = pictures && sprites_seen(screen);
    letters = letters_seen(screen);
    locker = consoles_there() && pictures && locker_seen(screen);
    pads = !controllers_wanted() && pads_seen(screen);
    if (!small && !letters && !locker && !pads) return done;
    if (!done) {
        plain_picture(out, screen);
        enhance_what = "small";
    }
    read_palette();
    if (locker) locker_paint(&canvas, locker_room_pixel);
    if (pads) pads_paint(&canvas);
    if (small) sprites_paint(&canvas);
    if (letters) letters_paint(&canvas);
    return 1;
}

void enhance_init(const char *dir, const char *data_dir) {
    uint32_t *menu;
    ready = 1;
    consoles_find(dir);
    menu = load_screen("p:TITLE0");
    main_menu_init(data_dir, menu ? menu : load_screen("s:DE"));
    menu_song_init(data_dir);
    costumes_init(dir);
    if (!consoles_there()) return;
    rooms_init();
    controllers_init(data_dir);
    courts_init(psx_dir, saturn_dir);
    sprites_init(saturn_dir);
    sprites_init(psx_dir);
    letters_init(psx_dir);
    backgrounds_init(data_dir);
    trophy_room_init();
    loading_init();
}
