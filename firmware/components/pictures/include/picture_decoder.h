/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  RGB565 picture in LVGL byte order with packed rows (stride = width * 2)
 */
typedef struct {
    uint16_t *pixels;
    int width;
    int height;
} picture_image_t;

/**
 * @brief  Prepare the hardware JPEG decoder; decoding still works in software without it.
 *         Call it from any task that decodes; it stays ready from then on.
 */
esp_err_t picture_decoder_init(void);

/**
 * @brief  Whether the file name has a picture extension the decoder reads (JPEG or PNG)
 */
bool picture_is_picture(const char *name);

/**
 * @brief  Decode a JPEG or PNG file into a working copy for display
 *
 *         Large pictures shrink until their shorter side is `cover` pixels, and the longer side
 *         stays within `max_side`; smaller pictures keep their size. EXIF orientation is applied.
 *         The file is read completely before decoding, so it is closed when `read_done` runs.
 *
 * @param[out] reason  On failure, a short explanation for the user
 */
esp_err_t picture_decode_file(const char *path, int cover, int max_side, picture_image_t *out, const char **reason,
                              void (*read_done)(void *ctx), void *ctx);

/** Where picture_decode_memory() reads from. Free it with free(). */
uint8_t *picture_buffer_alloc(size_t size);

/**
 * @brief  Like picture_decode_file(), for a picture in a buffer from picture_buffer_alloc(), which may change
 */
esp_err_t picture_decode_memory(uint8_t *data, size_t size, int cover, int max_side, picture_image_t *out,
                                const char **reason);

void picture_image_free(picture_image_t *img);

/**
 * @brief  Scale the region (sx, sy, sw, sh) of `src` into `dst` (dst_w x dst_h)
 *
 *         Shrinking averages every source pixel; enlarging interpolates bilinearly.
 */
void picture_resample(const picture_image_t *src, int sx, int sy, int sw, int sh, uint16_t *dst, int dst_w,
                      int dst_h);

#ifdef __cplusplus
}
#endif
