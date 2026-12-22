#pragma once

#include <functional>
#include <string>

/**
 * Firmware from the internet: whether there is newer one for this board, and installing it. Where it comes from is
 * CONFIG_BONOBOS_UPDATES. Only what is signed with this firmware's own key gets installed. See docs/updates.md.
 */
namespace releases {

struct State {
    bool available = false;         // Whether this firmware knows a place to look
    bool checking = false;
    bool checked = false;           // At least once since starting
    std::string version;            // Newer than the one that runs, or empty
    std::string notes;              // What is new in it, for a person
    int size = 0;                   // In bytes, for all of it
    std::string problem;            // Why the last check or installation failed
};

/**
 * Puts back what an update that didn't work out had replaced. Call before anything reads fonts from the flash, on a
 * stack in internal RAM.
 */
void recover();

/**
 * What the last update replaced isn't needed any more. Call before something else changes the files or the firmware, on a
 * stack in internal RAM.
 */
void forget_replaced();

/**
 * Looks once a day from now on. Call after github::start().
 *
 * @param busy  Says why the screen must not be covered now, or null. Called from other tasks.
 */
void start(std::function<const char *()> busy);

State state();
/** Rises with every change of state() */
int revision();

/** These return at once */
void check();
/** Covers the screen with its progress, and restarts the device when done */
void install();

} // namespace releases
