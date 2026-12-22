#include "board_id.h"

// At a fixed place in the image, right after ESP-IDF's own description, so that it can be read before installing
const __attribute__((section(".rodata_custom_desc"))) board_id_t custom_app_desc = {
    .magic = BOARD_ID_MAGIC,
    .board = BONOBOS_BOARD,
};
