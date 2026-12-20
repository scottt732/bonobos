#pragma once

#include <memory>
#include <string>

#include "esp_elf.h"
#include "bonobos.h"

namespace app_host {

// An app's code in memory. Needs the LVGL lock and a stack in internal RAM.
class Program {
public:
    // Says why not in error, as a sentence for the person
    static std::unique_ptr<Program> load(const std::string &file, bos_self_t *self, const char *&error);
    ~Program();

    const bos_app_t &app() const { return *_app; }

private:
    Program() = default;

    esp_elf_t _elf = {};
    uintptr_t _start = 0;
    size_t _size = 0;
    const bos_app_t *_app = nullptr;
};

} // namespace app_host
