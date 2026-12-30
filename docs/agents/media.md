# Sound, video and pictures
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). Use this page to play a sound or a song, to show a video, or to show many pictures from files. For one or two pictures, `bare_image_load` in the guide is enough. Bare has no microphone and no camera.

**A player** with a song that the program computes, so you need no file. To play a file, write `BareSound song = bare_sound_load("song.wav");` in place of the line with `bare_sound(`, and take out `notes`, `wave`, the first `for` with its `{ }`, `RATE`, `FRAMES` and `math.h`.
```c
/* melody.c */
#include "bare.h"
#include <math.h>

#define RATE   48000        /* samples for one second */
#define FRAMES (RATE * 4)   /* four seconds */

int main(void) {
    static const float notes[8] = { 262, 294, 330, 349, 392, 440, 494, 523 };
    static float wave[FRAMES];
    float at = 0, volume = 60;   /* seconds; percent */
    bool  playing = false;
    for (int i = 0; i < FRAMES; i++) {
        int from = i % (RATE / 2);   /* a note is half a second long */
        wave[i] = 0.4f * (1 - from / (RATE / 2.0f)) * sinf(6.2832f * notes[i / (RATE / 2)] * from / RATE);
    }
    bare_window(480, 250, "Melody");
    BareSound song = bare_sound(wave, FRAMES, 1, RATE);
    float length = (float)bare_sound_length(song);
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        if (playing) {
            bare_every(0.1f);   /* or the app sleeps while the song plays */
            at = (float)bare_sound_position(song);
            if (at < 0) playing = false, at = 0;   /* -1: it is over */
        }
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 18) {
            bare_row(.width = BARE_GROW, .gap = 16, .align = BARE_CENTER) {
                if (bare_button(playing ? "Pause" : "Play", .style = &t->primary).clicked) {
                    playing = !playing;
                    if (playing) bare_sound_play_at(song, volume / 100 + 0.0001f, at);   /* with 0 it would not start */
                    else bare_sound_stop(song);
                }
                if (bare_button("From the start").clicked) {
                    bare_sound_stop(song);
                    bare_sound_play_at(song, volume / 100 + 0.0001f, 0);
                    playing = true, at = 0;
                }
                bare_text(bare_fmt("%d:%02d of %d:%02d", (int)at / 60, (int)at % 60, (int)length / 60, (int)length % 60), .size = 20);
            }
            bare_row(.width = BARE_GROW, .height = 8, .radius = 4, .color = t->border, .a11y = { .role = BARE_ROLE_PROGRESS, .label = "Position", .now = at, .max = length }) {
                bare_box(.width = BARE_PERCENT(100 * at / length), .height = 8, .radius = 4, .color = t->accent);
            }
            bare_text(bare_fmt("Volume: %.0f%%", (double)volume), .color = t->muted);
            if (bare_slider(&volume, 0, 100, .label = "Volume", .width = BARE_GROW)) bare_sound_volume(song, volume / 100);
        }
    }
    bare_quit();
}
```
```
# melody.test
expect text "0:00 of 0:04"
click button "Play"
wait 1.5
click button "Pause"
expect text "0:01 of 0:04"
wait 2
expect text "0:01 of 0:04"
click button "Play"
wait 0.5
expect text "0:02 of 0:04"
click button "From the start"
expect button "Pause"
wait 4.5
expect button "Play"
expect text "0:00 of 0:04"
click slider "Volume"
expect text "Volume: 50%"
```
**In a test no sound is heard.** The time goes on as if it played, so a test sees `bare_sound_position`, but not if the sound is right or loud enough. A click takes about 0.3 seconds of this time. Tell the user to listen once. The bar jumps from place to place. A slider in its place would glide, and a test waits up to 5 seconds after each command until nothing glides any more: a short song is over by then.

## Pieces
**A short sound for a click.** Before the loop, after `bare_window`: `BareSound ding = bare_sound_load("ding.wav");`. A missing file gives 0, and playing 0 does nothing.
```c
if (bare_button("Send").clicked) bare_sound_play(ding, 0.5f);
```
**A video with its sound.** The sound is the clock, and the picture for that time is copied into an image. Before the loop, after `bare_window`: `Film film = film_open("clip.mp4");`. In the loop: `film_show(&film);`
```c
/* outside */
typedef struct { BareVideo video; BareSound sound; BareImage image; double start; } Film;

static Film film_open(const char *path) {
    Film f = { .video = bare_video_load(path, .width = 1280, .height = 720), .sound = bare_sound_load(path), .start = bare_time() };
    bare_sound_play_at(f.sound, 1, 0);
    return f;
}

static void film_show(Film *f) {
    int w = 0, h = 0;
    BareVideoInfo info = bare_video_info(f->video);
    double at = f->sound ? bare_sound_position(f->sound) : bare_time() - f->start;   /* a video can have no sound */
    if (info.failed) { bare_continuous(false); bare_text("This video can't be shown here."); return; }
    if (info.ready && info.duration > 0 && at > info.duration) at = -1;
    const unsigned char *pixels = at >= 0 ? bare_video_pixels(f->video, at, &w, &h) : NULL;
    if (pixels && !f->image) f->image = bare_image_from_pixels(w, h, pixels);
    else if (pixels) bare_image_update(f->image, pixels);
    bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = f->image, .image_fit = BARE_FIT_COVER);   /* fills the box: the edges can be cut off */
    bare_continuous(at >= 0);
}
```
To stop it: `bare_sound_stop(film.sound); bare_continuous(false);`, and don't call `film_show` any more. Without the second call the app draws all the time. When you don't need it any more: `bare_video_free`, `bare_sound_free` and `bare_image_free`.

**Pictures from many files.** `bare_picture` loads in the background and lets go of what isn't shown. Call it in each frame, not before the loop. A GIF moves, and a video shows a few of its seconds without sound.
```c
bare_box(.width = 160, .height = 90, .radius = 8, .color = bare_theme()->surface, .image = bare_picture(path, .width = 320, .height = 180));
if (bare_picture_failed(path, (BarePictureOptions){ .width = 320, .height = 180 })) bare_text("No picture");   /* the same numbers */
```
`.width` and `.height` are the pixels to keep. Take twice the size of the box, so that it is sharp on every screen. The picture is cut to that shape.

**A file that the user drops on the window.** The path is there for one frame only, so it is copied. In a test: `drop "a.png"`. It drops the file where the mouse is.
```c
/* outside */
#include <stdio.h>

static void drop_area(void) {
    static char file[512] = "";
    const char *dropped = bare_file_dropped();
    if (dropped) snprintf(file, sizeof file, "%s", dropped);
    bare_text(bare_files_over() ? "Let it go here" : file[0] ? file : "Drop a picture on this window");
}
```
**A picture that the program draws.** Four bytes for each pixel: red, green, blue, alpha, row by row from the top. Make it once, and change it with `bare_image_update`.
```c
static unsigned char pixels[64 * 64 * 4];
static BareImage drawn = 0;
for (int k = 0; k < 64 * 64; k++) pixels[4 * k] = (unsigned char)(k % 64 * 4), pixels[4 * k + 3] = 255;
if (!drawn) drawn = bare_image_from_pixels(64, 64, pixels);
else if (on) bare_image_update(drawn, pixels);   /* on: something has changed */
bare_box(.width = 128, .height = 128, .image = drawn);
```

## Calls
| Call | What it does |
|---|---|
| `bare_sound_load(path)` | the whole file into memory: about 23 MB for a minute. The app stands still until it is loaded. 0: it can't be read |
| `bare_sound(samples, frames, channels, rate)` | a sound from numbers between -1 and 1. `channels`: 1, or 2 for stereo. The numbers are copied |
| `bare_sound_play(sound, 0.5f)` | plays it once. Volume from 0 to 1. With 0 it doesn't start at all. At most 8 sounds at the same time |
| `bare_sound_play_at(sound, 1, 30)` | from second 30 on |
| `bare_sound_loop(sound, 0.3f)` | again and again, until `bare_sound_stop(sound)` |
| `bare_sound_volume(sound, 0.8f)` | for all that plays of it now |
| `bare_sound_position(sound)` | seconds, or -1 if it isn't playing. Its type is `double` |
| `bare_sound_samples(sound, &frames, &channels, &rate)` | the numbers of a loaded sound, to draw a wave |
| `bare_video_load(path, .width = 640, .height = 360)` | opens a video. Width and height are the most that you need |

At most 64 sounds and 16 videos are open at the same time.

## On which system
| | Windows | Linux | macOS |
|---|---|---|---|
| `bare_sound_load` | WAV, MP3, AAC, FLAC, WMA, and the sound of a video | only WAV | only WAV |
| hearing the sound, dropping a file with a real mouse | made for it, not checked by hand | not checked | not checked |
| `bare_video_load` | MP4 and what else the system can play | not there: `.failed` is true | not there: `.failed` is true |
| `bare_picture` | PNG, JPEG, BMP, TGA, GIF, WebP, HEIC, TIFF if the system can, and videos | PNG, JPEG, BMP, TGA, GIF | PNG, JPEG, BMP, TGA, GIF |

If your app has to work on all of them, use WAV for sounds and PNG or JPEG for pictures, and test for `.failed` before you show a video.

## Traps
| What you see | Repair |
|---|---|
| the time of the song stands still | the app sleeps: `bare_every(0.1f)` while it plays |
| a click plays nothing | the path is wrong: it starts in the folder where the app is started. `bare_sound_load` gave 0 |
| `bare test` says that a file is loaded in every frame | `bare_sound_load` and `bare_image_load` stand before the loop. Only `bare_picture` belongs in it |
| after a pause the song begins at 0 | `bare_sound_stop` forgets the place: keep it in a variable, as `at` in the program |
| the second click of a fast song plays it twice | `bare_sound_stop(song);` before `bare_sound_play_at` |
| a video runs away from its sound | use `bare_sound_position` as its time, not a time of your own |
