#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

/**
 * Files on the memory card, which can leave at any time for the computer. Paths are relative to
 * the top of the card.
 */
namespace card_files {

struct Bytes {
    std::shared_ptr<uint8_t> data;      // Null when the file could not be read
    size_t size = 0;
};

/** Keeps the card here while a file is open. Never wait for the LVGL lock while holding one. */
class Hold {
public:
    Hold();
    ~Hold();
    Hold(const Hold &) = delete;
    Hold &operator=(const Hold &) = delete;

    /** The card is here. */
    explicit operator bool() const;
    void release();

private:
    bool _held = true;
};

/** Call after storage_service_init(). */
void start();

/** Runs jobs in order on a background task. A job must not write to the built-in flash. */
void run(std::function<void()> job);

/** Runs a job now, and again each time the card comes back. */
void run_with_card(std::function<void()> job);

std::string full_path(const std::string &path);

/** "pictures/milky_way.jpg" is called "milky way". */
std::string display_name(const std::string &path);

/** Files in a folder with one of these endings, in order of name. */
std::vector<std::string> list(const char *folder, std::initializer_list<const char *> endings);

Bytes read(const std::string &path, size_t max_size);

} // namespace card_files
