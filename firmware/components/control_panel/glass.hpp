#pragma once

#include "lvgl.h"

/** What is on the screen, blurred and darkened, to put under something that should look like glass */
namespace glass {

// Takes about a tenth of a second. Null when there is no memory.
lv_draw_buf_t *take(lv_obj_t *screen);
void free(lv_draw_buf_t *picture);

} // namespace glass
