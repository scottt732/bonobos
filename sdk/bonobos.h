#pragma once

/*
 * Everything the device offers to apps, together with LVGL. An app defines `bos_app` and is called on
 * the screen's task, so it may use LVGL anywhere and must never wait. See
 * docs/apps.md.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOS_API 16                 /* Raise when anything is added. Never change what is here. */
#define BOS_SCREEN 466             /* The screen is a circle this wide */

/* Any of these may be left out */
typedef struct {
    void (*start)(void);            /* Once, when the app was loaded. Constructors can't use the device yet. */
    void (*open)(lv_obj_t *screen); /* Fill the screen. It is deleted after close() */
    void (*close)(void);
    void (*pause)(void);            /* Another screen comes to the front */
    void (*resume)(void);
    bool (*back)(void);             /* Return false to close the app */
    void (*turn)(int steps);        /* The dial, while in front */
    uint32_t tick_ms;
    void (*tick)(void);             /* Also after close(), for as long as busy() gives a reason */
    /* Why the screen must not be covered and the app must stay in memory, as a sentence for the
     * person, or NULL */
    const char *(*busy)(void);
} bos_app_t;

extern const bos_app_t bos_app;

/* This app, which some functions below need */
typedef struct bos_self bos_self_t;
extern bos_self_t *bos_self;

/* Settings, kept in data/<id> when the app is updated. Saved shortly after a change. */
int bos_get_int(bos_self_t *self, const char *name, int otherwise);
void bos_set_int(bos_self_t *self, const char *name, int value);
/* Returns the length, which may be more than fits */
size_t bos_get_text(bos_self_t *self, const char *name, const char *otherwise, char *text, size_t size);
void bos_set_text(bos_self_t *self, const char *name, const char *text);

void bos_log(bos_self_t *self, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* On and off times in milliseconds, starting with on: up to 16, each at most 500 */
void bos_buzz(const uint16_t *pattern_ms, size_t count);
/* For screens where a tap anywhere must reach the app: the control panel can't be pulled over it. It can
 * again when the app closes. */
void bos_hide_microphone(bool hidden);

/* Home Assistant */

/* Follows an entity, such as switch.kitchen, from now on */
int bos_ha_watch(const char *entity);

typedef struct {
    bool connected;
    uint32_t connected_ms;          /* How long states of this entity could have come */
    bool known;                     /* Home Assistant never answers for an entity it doesn't have */
    char state[64];
} bos_ha_state_t;

void bos_ha_get(int entity, bos_ha_state_t *state);

typedef struct {
    const char *name;
    const char *value;
    bool is_template;               /* Home Assistant renders the value first */
} bos_ha_field_t;

typedef enum {
    BOS_HA_WAITING,
    BOS_HA_DONE,
    BOS_HA_FAILED,                 /* Refused, or never sent */
    BOS_HA_LOST,                   /* Sent, but the connection dropped before a reply */
} bos_ha_result_t;

/* Runs an action, such as switch.turn_off, once. Only the latest few results are remembered. */
uint32_t bos_ha_call(const char *action, const bos_ha_field_t *fields, size_t count);
bos_ha_result_t bos_ha_result(uint32_t call);
/* False until an action was ever answered: Home Assistant may not allow the device to perform any */
bool bos_ha_actions_answered(void);

/* The look of the device's own pages. Text uses the font picked in Settings. */

#define BOS_COLOR_TEXT 0xFFFFFF
#define BOS_COLOR_HINT 0x8E929E
#define BOS_COLOR_ACCENT 0x3D9BFF

const lv_font_t *bos_font(int size);   /* Up to 44 */
const lv_font_t *bos_font_text(void);

lv_obj_t *bos_ui_plain(lv_obj_t *parent);      /* An object without any style */
lv_obj_t *bos_ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color);
/* "< title" at the top of a page. A tap on it calls back. */
lv_obj_t *bos_ui_title(lv_obj_t *page, const char *title, lv_event_cb_t back, void *user_data);
/* A scrolling column for the following, below the title */
lv_obj_t *bos_ui_column(lv_obj_t *page);
void bos_ui_scroll(lv_obj_t *column, int steps);
/* value may be NULL */
lv_obj_t *bos_ui_row(lv_obj_t *column, const char *title, const char *value, lv_event_cb_t tapped, void *user_data);
lv_obj_t *bos_ui_button(lv_obj_t *parent, const char *text, bool danger, lv_event_cb_t tapped, void *user_data);
lv_obj_t *bos_ui_note(lv_obj_t *column, const char *text);
void bos_ui_set_enabled(lv_obj_t *control, bool enabled);

/*
 * Since version 2
 */

/* Keeps the app in memory, and its tick() running, after it is closed and after the device restarts. For
 * timers and the like. Unlike busy(), other screens may cover it. */
void bos_stay(bos_self_t *self, bool stay);
/* Brings the app to the front. False while it would cover something important: try again later. */
bool bos_show(bos_self_t *self);
/* Closes the app, if it is in front */
void bos_leave(bos_self_t *self);
/* Plays a short alarm, about a second, with a buzz. Not while someone is talking to the device. */
void bos_chime(void);

/* For LV_SYMBOL_..., which the font picked in Settings doesn't have. Up to 44. */
const lv_font_t *bos_font_symbols(int size);

/* Follows an attribute, such as volume_level, like bos_ha_watch() follows the state */
int bos_ha_watch_attribute(const char *entity, const char *attribute);
/* The state or attribute when it can be longer than in bos_ha_get(). Returns its length. */
size_t bos_ha_get_text(int entity, char *text, size_t size);
/* Has Home Assistant render a template. When bos_ha_result() says it is done, read the answer. */
uint32_t bos_ha_ask(const char *question);
/* Runs an action that returns something, and has Home Assistant render `answer` with it as `response` */
uint32_t bos_ha_call_and_ask(const char *action, const bos_ha_field_t *fields, size_t count, const char *answer);
/* Returns the length, which may be more than fits. Only the latest few are remembered. */
size_t bos_ha_answer(uint32_t call, char *text, size_t size);

/* A JPEG or PNG picture, loaded in the background. Delete the image object that shows it first. */
typedef struct bos_picture bos_picture_t;
/* The address is either complete (http://..., or https://... of xlinx) or starts with / for one in Home Assistant, such as the
 * attribute entity_picture. Large pictures shrink until their shorter side is `cover` pixels. */
bos_picture_t *bos_picture_load(const char *address, int cover);
typedef enum {
    BOS_PICTURE_WAITING,
    BOS_PICTURE_READY,
    BOS_PICTURE_FAILED,
} bos_picture_state_t;
bos_picture_state_t bos_picture_state(const bos_picture_t *picture);
/* For lv_image_set_src(), or NULL while it isn't ready */
const lv_image_dsc_t *bos_picture_image(const bos_picture_t *picture);
void bos_picture_free(bos_picture_t *picture);

/*
 * Since version 4
 */

/* A menu of the app's own, for what doesn't belong on its main screen. It comes when someone pulls down
 * from the top edge while the app is in front, and "< Device" on it leads to Wi-Fi, volume and the like.
 * Without one, those come at once.
 *
 * `fill` is called each time, with an empty page the size of the screen. Keep clear of the top 104 pixels;
 * bos_ui_column() does. The page is deleted when the menu closes or someone goes on to the device's own panel, also
 * while the app goes on: forget its objects at LV_EVENT_DELETE. `turn` gets the dial while the menu shows, and may be
 * NULL. A NULL `fill` takes the menu away. */
void bos_menu(bos_self_t *self, void (*fill)(lv_obj_t *page), void (*turn)(int steps));
/* Closes the menu, if it is open */
void bos_menu_close(bos_self_t *self);

/*
 * Since version 5
 */

/* A note for bos_tones(). hz 0 is a rest. */
typedef struct {
    uint16_t hz;
    uint16_t ms;
} bos_tone_t;
/* Plays a few notes, up to 16 and 3 seconds in all, on the speaker, without a buzz. Not while someone is
 * talking to the device. A call while notes play replaces them. */
void bos_tones(const bos_tone_t *tones, size_t count);

/*
 * Since version 6
 */

/* xlinx: what its engine shows on this device, such as the pictures of a website, and input for it. See apps/xlinx in
 * the marketplace. All of these are quick: they copy from the firmware's link only when something changed. Text that
 * doesn't fit is cut between characters, and an address or the id of an entry that doesn't fit is left out. */
typedef struct {
    bool connected;                 /* To the MQTT broker that xlinx uses */
    int depth;                      /* Scenes on the device; 1 is the engine's own */
    char device_id[24];             /* Such as knob-3f2a; empty until the link was set up */
    char scene_id[48];
    char bound_app_id[48];          /* For the engine's own scene, else empty */
    uint32_t version;               /* Changes whenever anything here, in the scene or in its items changes */
} bos_xlinx_status_t;
void bos_xlinx_status(bos_xlinx_status_t *status);

typedef struct {
    char type[24];                  /* "gallery", "list", "panel" or "value", or empty for the engine's own.
                                     * "unreadable": something came damaged or too long */
    int count;                      /* Items to read with bos_xlinx_item(0 .. count - 1), in a gallery or list */
    int selected_index;             /* What to show, as an index among all the items, or -1. The one to draw is
                                       bos_xlinx_item(selected_index - window_start). It includes turns that the
                                       engine hasn't applied yet. */
    int window_start;               /* Item 0 is item window_start of them all */
    int total;                      /* -1 when it isn't known */
    bool more;                      /* There are items after the window */
    bool app_away;                  /* What is behind the scene has gone quiet; it may come back */
    uint32_t version;               /* As in bos_xlinx_status_t */
} bos_xlinx_scene_info_t;
void bos_xlinx_scene_info(bos_xlinx_scene_info_t *info);

typedef struct {
    char id[48];
    char label[64];
    char image[160];                /* http://... for bos_picture_load(), or empty. A list has no pictures. */
} bos_xlinx_item_t;
/* Item `index` of the window, 0 .. count - 1. False outside it. */
bool bos_xlinx_item(int index, bos_xlinx_item_t *item);

/* Each of the following is false when the scene is another */

/* "gallery" and "list" */
typedef struct {
    char affordance[64];            /* What it is a list of, to the app behind it */
    char prompt[96];                /* What is being chosen, or empty */
    bool loading;                   /* It is still being opened */
} bos_xlinx_list_t;
bool bos_xlinx_list(bos_xlinx_list_t *list);

/* "panel": more about something, and what can be done with it */
typedef struct {
    char title[128];
    char text[1024];
    char image[256];
    int count;                      /* Entries to read with bos_xlinx_entry(0 .. count - 1) */
    int selected_index;             /* -1: none is marked; they are tapped */
    bool app_away;
} bos_xlinx_panel_t;
bool bos_xlinx_panel(bos_xlinx_panel_t *panel);

typedef struct {
    char id[64];                    /* The target for bos_xlinx_touch() */
    char label[96];
    bool enabled;
    bool has_state;                 /* It is on or off */
    bool on;
} bos_xlinx_entry_t;
bool bos_xlinx_entry(int index, bos_xlinx_entry_t *entry);

/* "value": a number in a range */
typedef struct {
    char title[128];
    char image[256];
    char unit[16];                  /* "s", "%" or empty */
    double value;                   /* What to show. It includes turns that the engine hasn't applied yet. */
    double min, max, step;
    bool app_away;
} bos_xlinx_value_t;
bool bos_xlinx_value(bos_xlinx_value_t *value);

/* Something to say briefly over any scene, once for each id. False when there is nothing. */
typedef struct {
    char id[64];
    char text[256];
    bool ok;
} bos_xlinx_notice_t;
bool bos_xlinx_notice(bos_xlinx_notice_t *notice);

/* What a menu of the app's own, as with bos_menu(), would open here. False when opening it would do nothing. Tell the
 * engine with the gestures "open" and "close" of the component "menu"; more than one "close" does no harm. Never open
 * a menu because this says `open`: only a person does that. */
typedef struct {
    char label[64];                 /* What it is for, such as "Save", or empty */
    bool open;                      /* The scene was opened through the menu, and belongs on its page */
    bool answered;                  /* The engine has heard the last of these gestures. Until then, `open` is old news. */
} bos_xlinx_menu_t;
bool bos_xlinx_menu(bos_xlinx_menu_t *menu);

/* Dial steps; they show in selected_index and value at once */
void bos_xlinx_turn(int steps);
/* A gesture on a component of the board's xlinx.json, such as "tap", "long_press" or "swipe_left" on "screen_touch".
 * target: the id of the entry it was made on, or NULL. */
void bos_xlinx_touch(const char *component, const char *gesture, const char *target);

/*
 * Since version 7
 */

/* Why xlinx isn't connected or, while it is, what the broker keeps from this device, such as "The broker refused the
 * sign-in". It never names the address or the account. False while all is well, and before the first try has ended.
 * bos_xlinx_status_t's version changes with it. */
typedef struct {
    char title[80];
    char help[256];                 /* What to do about it */
} bos_xlinx_trouble_t;
bool bos_xlinx_trouble(bos_xlinx_trouble_t *trouble);

/*
 * Since version 8
 */

/* Pictures for controls: Phosphor Icons 2.1, bold. bos_icon() turns a name of https://phosphoricons.com, such as
 * "floppy-disk", into the text of a label with this font. False, and no text, if there is none by that name: write a word
 * then. There are no logos of companies. Sizes are from 12 to 96. */
const lv_font_t *bos_font_icons(int size);
bool bos_icon(const char *name, char text[4]);

/* The picture that an app wants for an entry of a panel, already the right one if it is on or off. False if it has none.
 * alone: where there is a picture for the name, it needs no words beside it, as for play and next. */
bool bos_xlinx_entry_icon(int index, char name[49], bool *alone);

/*
 * Since version 9
 */

/* How item `index` of a gallery or list is, for a mark on it. Never tell it by color alone. False outside the window. */
typedef struct {
    bool has_state;                 /* A tap can change `on`, such as whether a photo is picked */
    bool on;
    char state[16];                 /* How the app behind it reads it: "active", "pending", "recording", "waiting",
                                       "failed", "done", "aside" or "empty". Mostly empty. */
} bos_xlinx_item_mark_t;
/* Read it whenever bos_xlinx_status_t's version changes. A tap on a picture with has_state does nothing unless the app has
 * read the marks of what it shows: the person couldn't see what the tap changed. */
bool bos_xlinx_item_mark(int index, bos_xlinx_item_mark_t *mark);

/*
 * Since version 10
 */

/* The target of a tap on the notice, as of bos_xlinx_notice(). Then draw it as something to press, for as long as there
 * is a notice. False: there is nothing to open, and a tap on it should do nothing. */
bool bos_xlinx_notice_opens(char target[64]);

/* Apps have something to tell that nobody has answered, whatever the scene shows. False when they don't. */
typedef struct {
    int count;
    bool urgent;
    char opens[64];                 /* The target of a tap on a sign that says so. Empty: a tap can't open it. */
} bos_xlinx_waiting_t;
bool bos_xlinx_waiting(bos_xlinx_waiting_t *waiting);

/*
 * Since version 11
 */

typedef enum {
    BOS_TWO_FINGERS_TAP = 1,
    BOS_TWO_FINGERS_LEFT,           /* Both moved to the left */
    BOS_TWO_FINGERS_RIGHT,
} bos_two_fingers_t;
/* What someone does with two fingers anywhere on the screen, while the app is in front and no menu lies over it. From the
 * second finger on, the widgets get nothing of it. Few know of it: whatever it does must be possible in another way too.
 * NULL: no longer. */
void bos_two_fingers(bos_self_t *self, void (*on)(bos_two_fingers_t what));

/* A press of a component of the board's xlinx.json whose kind is "press", such as "two_tap" */
void bos_xlinx_press(const char *component);

/*
 * Since version 12
 */

/* More of a "value" scene: a second line for its title, and what a tap that names nothing does. Draw that as a small
 * sign and not as a button, as the whole screen takes the tap. */
typedef struct {
    char caption[128];              /* Such as who plays the song. Mostly empty. */
    bool has_tap;                   /* False: a tap does nothing here */
    char tap_label[64];             /* "Pause" */
    char tap_icon[49];              /* For bos_icon(). May be empty. */
    bool tap_enabled;               /* False: not now */
    bool tap_has_state;             /* It is on or off */
    bool tap_on;
} bos_xlinx_value_more_t;
bool bos_xlinx_value_more(bos_xlinx_value_more_t *more);

/*
 * Since version 13
 */

/* More of an entry of a panel. False outside them. */
typedef struct {
    bool reads;                     /* Only to be read, such as a temperature: a press does nothing. Don't draw it as a
                                       button, and don't dim it. Its value comes last, so that is not what to cut off. */
    bool assumed;                   /* `on` is what was sent last, and nothing says whether it is so: "~" beside it */
    bool read_first;                /* The whole title and text of the panel come before a tap on it, as for a command
                                       that an agent wants to run: see bos_xlinx_shows_all_of() */
} bos_xlinx_entry_more_t;
bool bos_xlinx_entry_more(int index, bos_xlinx_entry_more_t *more);

/* The number of a "value" scene is what was sent last, and nothing says whether it is so: write "~35 %" */
bool bos_xlinx_value_assumed(void);

/* Once a panel is drawn: this title and text, as they were read, are all there to be read, with nothing cut. They may have
 * to be scrolled to. Without it nothing comes of a tap on an entry that is read_first. It counts for these words alone, so
 * it ends by itself when others come. NULL: something is cut, or lies over them, such as a notice. */
void bos_xlinx_shows_all_of(const char *title, const char *text);

/*
 * Since version 14. Firmware from then on also offers what the component kit takes from the C library and LVGL: arxenal/README.md
 */

/* How much there still is, to log it or to show it. Quick enough for every page an app makes, but not for every frame. */
typedef struct {
    size_t free;                    /* Bytes that malloc() could still give in all, in pieces of any size */
    size_t free_inside;             /* Those of them that are in the chip itself. The device needs these to go on */
    size_t stack_never_used;        /* Of the task that LVGL and apps run in, since the start. Too hopeful: a frame may be larger
                                       than what was written in it. 0: not known */
} bos_memory_t;
void bos_memory(bos_memory_t *memory);

/*
 * Since version 15. Firmware from then on also offers cJSON to apps, whose header is in the SDK.
 */

/* What xlinx's engine sent last for this device, as JSON: the `endpoints/.../state` message of XLINK_PROTOCOL.md. It has all that
 * bos_xlinx_list() and the others leave out, also what this firmware doesn't know yet. NULL: there is nothing, or it can't be read.
 * It stays as it is until the app reads the state again after bos_xlinx_status_t's version has changed, so take what you need of it
 * at once. An app that reads it shows the marks of pictures: see bos_xlinx_item_mark(). */
const char *bos_xlinx_state(size_t *length);

/* What this device shows ahead of that, as the engine will say it too: turns and presses that are still on their way */
typedef struct {
    int selected_index;             /* In a list, a gallery or a panel. -1: none */
    double value;                   /* Of a "value" scene, or of the entry of a panel that the dial changes */
    bool editing;                   /* The dial changes the entry at selected_index, and goes no longer from one to the next */
} bos_xlinx_ahead_t;
void bos_xlinx_ahead(bos_xlinx_ahead_t *ahead);

/* Where a finger has put the `range` of a panel's entry, until the engine has heard of that. range: its `affordance`. False: nowhere, so
 * its `value` counts. For the entry that the dial changes it is in bos_xlinx_ahead_t already. */
bool bos_xlinx_ahead_of(const char *range, double *value);

/* What this app can draw of xlinx beyond what the board's xlinx.json says, for as long as the app is in memory: a JSON object with
 * `components` and `surfaces`, in each of them what to add, by the ids of xlinx.json, such as
 * {"surfaces": {"screen": {"arxenal": 12, "components": {"fader": {}}}}}. The engine then sends it. Say it in `start`. NULL: nothing
 * more. False: that isn't such an object, or names what the board doesn't have. */
bool bos_xlinx_draws(bos_self_t *self, const char *json);

/* A finger puts a range that the app draws somewhere. range: the `affordance` of a "value" scene, which shows it at once as the value of
 * bos_xlinx_ahead(), or of the `range` of a panel's entry, which shows it as bos_xlinx_ahead_of(). share: a share of its
 * way, from 0 to 1. view: the `view` of the state that was drawn when the finger went down, whatever has come since. Say it with each
 * move. It needs the gesture "drag": "adjust" on the touch screen: bos_xlinx_draws(). */
void bos_xlinx_drag(const char *range, double share, const char *view);

#ifdef __cplusplus
}
#endif
