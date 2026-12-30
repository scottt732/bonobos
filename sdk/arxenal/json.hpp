#pragma once

#include <string>
#include <utility>
#include <vector>
#include "semantics.hpp"

// The registry as an xlinx affordance document (protocol/schemas/affordances.schema.json), for whoever sends it.
// Nothing else in the kit needs this.
namespace arx {

// A section of a page, such as "Filter". Only the document says it, as `groups` and `group`: a device with few controls looks at one of them. On the page and in the registry a control keeps its whole name, such as "Filter, Cutoff", as
// whoever hears it there has nothing else to go by. It isn't what is one component: Affordance::together
struct DocumentGroup {
    std::string id{}, label{};
    std::vector<std::pair<std::string, std::string>> has{};     // What is in it: the id of each, and what it is called there, without the section: {"cutoff", "Cutoff"}
};

struct JsonOptions {
    std::string app{};          // Its id
    int version = 0;            // Left out if 0
    std::string title{};        // What people call it
    // Makes the keys of contexts differ from those before a restart. If operations come back with a key, set it on the registry
    // instead: Registry::set_boot()
    std::string boot{};
    // Marks the chosen items of lists with "on": true. xlinx's schema doesn't describe that yet, though it allows it.
    bool chosen = false;
    // Says why something is disabled, and what fields say about themselves: in `state`, "why", "required", "changed", "why_not" with
    // its id and words, and "now". xlinx's schema allows that too, without describing it
    bool more = false;
    // The sections of the page, in their order. One is left out while nothing that it has is there. What is in none is there whichever a device looks at. One that several name is in the last of them
    std::vector<DocumentGroup> groups{};
};

std::string to_json(const Registry &registry, const JsonOptions &options);

} // namespace arx
