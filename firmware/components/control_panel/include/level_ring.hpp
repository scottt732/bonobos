#pragma once

#include "lvgl.h"

/** A percentage set on a ring around the screen, by touch or with the dial */
class LevelRing {
public:
    struct Config {
        const char *symbol;         // Shown large in the middle
        const char *caption;        // Under the value
        int min;
        int (*get)(void);
        void (*set)(int percent);
        bool follow;                // The value also changes elsewhere; show it as it does
    };
    static const Config VOLUME, BRIGHTNESS;

    ~LevelRing();

    void create(lv_obj_t *parent, const Config &config);
    void remove();                  // The objects go with their parent
    void turn(int steps);
    void change(int percent);       // By this much

private:
    const Config *_config = nullptr;
    lv_obj_t *_arc = nullptr;
    lv_obj_t *_value = nullptr;
    lv_timer_t *_timer = nullptr;

    void apply(int percent, bool move_arc);
    void follow();
};
