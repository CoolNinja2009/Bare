/* What platform_sdl3.c makes of SDL's events, on SDL's dummy driver: nothing here can show a window. */
#include "bare/bare_backend.h"
#include "bare_test.h"
#include <SDL3/SDL.h>
#include <string.h>

BarePlatform bare__sdl3_platform(void);

static BarePlatform p;
static void *window;
static SDL_WindowID id;

static void push(SDL_EventType type, float x, float y, const char *file) {
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = id, e.motion.x = x, e.motion.y = y;
    } else {
        e.drop.windowID = id, e.drop.x = x, e.drop.y = y, e.drop.data = file;
    }
    SDL_PushEvent(&e);
}

/* What the app gets, without what the window itself brings. */
static int take(BareEvent *out, int max) {
    BareEvent all[64];
    void *of[64];
    int n = p.poll_events(all, of, 64, 0), kept = 0;
    for (int i = 0; i < n && kept < max; i++)
        if (of[i] == window && (all[i].kind == BARE_EVENT_MOUSE_MOVE || all[i].kind == BARE_EVENT_FILES_OVER || all[i].kind == BARE_EVENT_FILE_DROPPED ||
                                all[i].kind == BARE_EVENT_MOUSE_LEAVE))
            out[kept++] = all[i];
    return kept;
}

/* As a file that is dragged over the window and dropped: an app has to know where it is. */
TEST(a_dragged_file_moves_the_mouse) {
    BareEvent e[8];
    take(e, 8);
    push(SDL_EVENT_DROP_BEGIN, 0, 0, NULL);
    push(SDL_EVENT_DROP_POSITION, 40, 30, NULL);
    push(SDL_EVENT_DROP_POSITION, 55, 35, NULL);
    push(SDL_EVENT_DROP_FILE, 55, 35, "C:/a.txt");
    push(SDL_EVENT_DROP_COMPLETE, 55, 35, NULL);
    push(SDL_EVENT_MOUSE_MOTION, 55, 35, NULL);
    CHECK(take(e, 8) == 6);
    CHECK(e[0].kind == BARE_EVENT_FILES_OVER && e[0].as.over);
    CHECK(e[1].kind == BARE_EVENT_MOUSE_MOVE && e[2].kind == BARE_EVENT_MOUSE_MOVE);
    CHECK(e[3].kind == BARE_EVENT_FILE_DROPPED && !strcmp(e[3].as.file.path, "C:/a.txt"));
    CHECK(e[4].kind == BARE_EVENT_FILES_OVER && !e[4].as.over);
    CHECK(e[5].kind == BARE_EVENT_MOUSE_MOVE);
    CHECK_NEAR(e[2].as.mouse.x, e[5].as.mouse.x, 1e-4);   /* the same place in the same unit */
    CHECK_NEAR(e[2].as.mouse.y, e[5].as.mouse.y, 1e-4);
    CHECK(e[1].as.mouse.x < e[2].as.mouse.x && e[1].as.mouse.x > 0);
}

/* Dragged out again: SDL only says that the drag is over, and no motion follows. */
TEST(files_that_leave_take_the_mouse_along) {
    BareEvent e[8];
    take(e, 8);
    push(SDL_EVENT_DROP_BEGIN, 0, 0, NULL);
    push(SDL_EVENT_DROP_POSITION, 40, 30, NULL);
    push(SDL_EVENT_DROP_COMPLETE, 0, 0, NULL);
    push(SDL_EVENT_MOUSE_MOTION, 5, 5, NULL);   /* it is back: that comes after the leaving */
    CHECK(take(e, 8) == 5);
    CHECK(e[2].kind == BARE_EVENT_FILES_OVER && !e[2].as.over);
    CHECK(e[3].kind == BARE_EVENT_MOUSE_LEAVE);
    CHECK(e[4].kind == BARE_EVENT_MOUSE_MOVE);
}

/* The leaving is a second event out of one of SDL's. It waits for the next call when there is no room. */
TEST(the_leaving_is_not_lost_without_room) {
    BareEvent e[2];
    void *of[2];
    push(SDL_EVENT_DROP_BEGIN, 0, 0, NULL);
    push(SDL_EVENT_DROP_COMPLETE, 0, 0, NULL);
    CHECK(p.poll_events(e, of, 2, 0) == 2 && e[1].kind == BARE_EVENT_FILES_OVER);
    CHECK(p.poll_events(e, of, 2, 1) == 1 && e[0].kind == BARE_EVENT_MOUSE_LEAVE && of[0] == window);
}

TEST(a_drag_over_no_window_of_ours_is_nothing) {
    BareEvent e[8];
    SDL_WindowID real = id;
    id = 12345;
    push(SDL_EVENT_DROP_POSITION, 40, 30, NULL);
    id = real;
    CHECK(take(e, 8) == 0);
}

int main(void) {
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    p = bare__sdl3_platform();
    window = p.open_window(200, 100, "Never seen", 0, 1);
    const char *driver = SDL_GetCurrentVideoDriver();
    int n = 0;
    SDL_Window **all = SDL_GetWindows(&n);
    if (!window || n != 1 || !driver || strcmp(driver, "dummy")) { printf("no dummy window\n"); return 1; }
    id = SDL_GetWindowID(all[0]);
    SDL_free(all);
    RUN(a_dragged_file_moves_the_mouse);
    RUN(files_that_leave_take_the_mouse_along);
    RUN(the_leaving_is_not_lost_without_room);
    RUN(a_drag_over_no_window_of_ours_is_nothing);
    p.quit();
    return test_report();
}
