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

#define BOS_API 5                  /* Raise when anything is added. Never change what is here. */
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
/* The address is either complete (http://...) or starts with / for one in Home Assistant, such as the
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
 * bos_ui_column() does. The page is deleted when the menu closes, also while the app goes on: forget its
 * objects at LV_EVENT_DELETE. `turn` gets the dial while the menu shows, and may be NULL. A NULL `fill` takes
 * the menu away. */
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

#ifdef __cplusplus
}
#endif
