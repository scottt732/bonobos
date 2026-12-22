#pragma once

#include <optional>
#include <string>
#include <vector>

// What a release of the firmware looks like on the server. See docs/updates.md.
namespace releases {

/** From `git describe`: "v1.2.3", or "v1.2.3-4-gabcdef0" for 4 commits later */
struct Version {
    int major = 0, minor = 0, patch = 0, commits = 0;
    auto operator<=>(const Version &) const = default;
};

std::optional<Version> read_version(const std::string &text);
/** Whether one version replaces another. Not when either has no number, such as a build without tags. */
bool newer(const std::string &version, const std::string &than);

struct File {
    std::string path, hash;             // SHA-256 as hex
};

struct Release {
    std::string version, notes;         // What is new in it, for a person
    int size = 0;                       // Of all its files, in bytes
    File firmware;
    std::vector<File> files;            // For /flash, by their path there
};

/** The signed list, if it is a proper one for this board */
std::optional<Release> read_list(const std::string &list, const std::string &board);

/** Which of the files here may be removed when a release doesn't have them */
bool replaceable(const std::string &path);

/** Whether this looks like owner/name on GitHub, or an address without a / at the end */
bool is_repository(const std::string &source);
bool is_address(const std::string &source);

} // namespace releases
