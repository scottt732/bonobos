#pragma once

#include <string>

#include "cJSON.h"
#include "control_panel.hpp"

struct bos_self {
    std::string id;
    cJSON *settings = nullptr;
    bool changed = false;
    bool stay = false;                      // See bos_stay()
    bool in_front = false;
    control_panel::Menu menu;               // See bos_menu()

    explicit bos_self(std::string id);     // Reads data/<id>/settings.json
    ~bos_self();
    void save();                            // Only if something changed
    std::string folder() const;             // May not exist yet
};
