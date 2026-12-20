#pragma once

#include <functional>

#include "esp_err.h"

/** Files on the `apps` part of the built-in flash. They stay put when the firmware changes. */
namespace flash_files {

constexpr const char *ROOT = "/flash";

/** Without it the device still runs, with plainer text. */
esp_err_t init();

/**
 * Runs a job in the background with a stack in internal RAM, which reading flash needs. Without
 * the memory for it, the job runs here and now.
 */
void run(std::function<void()> job);

} // namespace flash_files
