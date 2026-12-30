#pragma once

/* What is inside of LVGL, for components that read when a touch was. LVGL's own header with this name has all of it, and needs
 * FreeRTOS. It only changes with LVGL, and then apps have to be built again anyway: see AGENTS.md. In a folder of its own, so
 * that no part of the firmware gets this one instead of LVGL's. */
#include "src/core/lv_obj_event_private.h"
#include "src/indev/lv_indev_private.h"
#include "src/misc/lv_timer_private.h"
