#pragma once

#include <string>
#include "semantics.hpp"

// The registry as an xlinx affordance document (protocol/schemas/affordances.schema.json), for whoever sends it.
// Nothing else in the kit needs this.
namespace kit {

struct JsonOptions {
    std::string app;            // Its id
    int version = 0;            // Left out if 0
    std::string title;          // What people call it
    std::string boot;           // Makes the keys of contexts differ from those before a restart
    // Marks the chosen items of lists with "on": true. xlinx's schema doesn't describe that yet, though it allows it.
    bool chosen = false;
};

std::string to_json(const Registry &registry, const JsonOptions &options);

} // namespace kit
