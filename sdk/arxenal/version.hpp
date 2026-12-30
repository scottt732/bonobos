#pragma once

namespace arx {

// Which round of the catalogue this is made from: `v` in each of its files, which test/run.sh writes from here. An app that tells others what it can draw says this number, and never one of its own
constexpr int CATALOGUE_VERSION = 17;

} // namespace arx
