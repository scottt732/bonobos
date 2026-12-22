#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BOARD_ID_MAGIC 0x424F5342

typedef struct {
    uint32_t magic;
    char board[60];         // The folder in boards/
} board_id_t;

extern const board_id_t custom_app_desc;

#ifdef __cplusplus
}
#endif
