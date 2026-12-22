#pragma once

#include <functional>
#include <string>
#include <vector>

/**
 * Lets a computer install files and firmware, by cable or Wi-Fi, while the screen says so. See
 * tools/bonobos.py and docs/computer-link.md.
 */
namespace host_link {

/** Call first. Keeps the log for computers that connect later. */
void keep_log();

/**
 * Call last at startup, after Wi-Fi and the screen.
 *
 * @param busy           Says why the screen must not be covered now, or null. Called from other tasks.
 * @param before_change  Called before firmware or its files arrive from a computer, on a stack in internal RAM.
 */
void start(std::function<const char *()> busy, std::function<void()> before_change);

/** Whether the device uses the network of the computer at the cable, with or without Wi-Fi */
bool shares_network();

/** Whether a computer is connected over Wi-Fi now */
bool network_in_use();

/**
 * For something else that needs the device to itself, such as an update from the internet. False while a computer does.
 * Until release(), computers are told to wait.
 */
bool claim();
void release();

/** New computers can ask to connect over Wi-Fi only while this is on */
void set_pairing(bool on);

/** Names of the computers allowed over Wi-Fi */
std::vector<std::string> computers();
void forget_computers();

} // namespace host_link
