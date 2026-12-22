#include "release.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace releases {

static constexpr const char *HEADER = "bonobos firmware 1\n";
static constexpr const char *BOARD = "board ", *VERSION = "version ", *SIZE = "size ", *NOTE = "note ";
static constexpr const char *FIRMWARE = "bonobos.bin";
static constexpr const char *FILES = "files/";
static constexpr size_t HASH_CHARS = 64, MAX_PATH = 160, MAX_NOTES = 600;

// Digits up to the first other character. Moves on past them.
static std::optional<int> number(const char *&at)
{
    int value = 0, digits = 0;
    for (; isdigit(static_cast<unsigned char>(*at)); at++, digits++) {
        value = value * 10 + (*at - '0');
        if (digits == 8) {
            return std::nullopt;
        }
    }
    return digits ? std::optional(value) : std::nullopt;
}

std::optional<Version> read_version(const std::string &text)
{
    Version version;
    const char *at = text.c_str();
    at += *at == 'v';
    for (int *part : {&version.major, &version.minor, &version.patch}) {
        const auto value = number(at);
        if (!value || (part != &version.patch && *at++ != '.')) {
            return std::nullopt;
        }
        *part = *value;
    }
    if (*at == '-' && isdigit(static_cast<unsigned char>(at[1]))) {
        const auto commits = number(++at);
        if (!commits || strncmp(at, "-g", 2) != 0) {
            return std::nullopt;
        }
        version.commits = *commits;
        return version;
    }
    return *at == '\0' || strcmp(at, "-dirty") == 0 ? std::optional(version) : std::nullopt;
}

bool newer(const std::string &version, const std::string &than)
{
    const auto a = read_version(version), b = read_version(than);
    return a && b && *a > *b;
}

static bool proper(const std::string &path)
{
    if (path.empty() || path.size() > MAX_PATH) {
        return false;
    }
    for (size_t start = 0; start <= path.size();) {
        const size_t end = std::min(path.find('/', start), path.size());
        if (end == start || path[start] == '.') {
            return false;
        }
        start = end + 1;
    }
    return std::none_of(path.begin(), path.end(), [](unsigned char c) { return c < ' ' || c == '\\'; });
}

static bool in(const std::string &path, std::initializer_list<const char *> folders)
{
    return std::any_of(folders.begin(), folders.end(), [&](const char *folder) { return path.starts_with(folder); });
}

bool replaceable(const std::string &path)
{
    return in(path, {"fonts/", "licenses/"});       // Someone may have added a wake word
}

// The rest of the next line, if it starts like this. Moves on past it.
static std::optional<std::string> line(const std::string &list, size_t &at, const char *start)
{
    const size_t end = list.find('\n', at);
    if (end == std::string::npos || list.compare(at, strlen(start), start) != 0) {
        return std::nullopt;
    }
    std::string rest = list.substr(at + strlen(start), end - at - strlen(start));
    at = end + 1;
    return rest;
}

std::optional<Release> read_list(const std::string &list, const std::string &board)
{
    const std::string start = std::string(HEADER) + BOARD + board + "\n";
    if (board.empty() || !list.starts_with(start)) {
        return std::nullopt;
    }
    Release release;
    size_t at = start.size(), end;
    const auto version = line(list, at, VERSION), size = line(list, at, SIZE);
    const char *digits = size ? size->c_str() : "";
    const auto bytes = number(digits);
    if (!version || !read_version(*version) || !bytes || *digits) {
        return std::nullopt;
    }
    release.version = *version;
    release.size = *bytes;
    while (const auto note = line(list, at, NOTE)) {
        release.notes += (release.notes.empty() ? "" : "\n") + *note;
    }
    if (release.notes.size() > MAX_NOTES ||
            std::any_of(release.notes.begin(), release.notes.end(), [](unsigned char c) { return c < ' ' && c != '\n'; })) {
        return std::nullopt;
    }
    for (; at < list.size(); at = end + 1) {
        end = list.find('\n', at);
        if (end == std::string::npos || end < at + HASH_CHARS + 2 || list[at + HASH_CHARS] != ' ') {
            return std::nullopt;
        }
        File file = {.path = list.substr(at + HASH_CHARS + 1, end - at - HASH_CHARS - 1), .hash = list.substr(at, HASH_CHARS)};
        if (!std::all_of(file.hash.begin(), file.hash.end(), [](unsigned char c) { return isdigit(c) || (c >= 'a' && c <= 'f'); })) {
            return std::nullopt;
        }
        if (file.path == FIRMWARE) {
            release.firmware = std::move(file);
            continue;
        }
        if (!file.path.starts_with(FILES)) {
            return std::nullopt;
        }
        file.path.erase(0, strlen(FILES));
        // Settings, stores and apps are in the same place, and are nobody's business here
        if (!proper(file.path) || !in(file.path, {"fonts/", "licenses/", "wakewords/"})) {
            return std::nullopt;
        }
        release.files.push_back(std::move(file));
    }
    return release.firmware.path.empty() ? std::nullopt : std::optional(std::move(release));
}

static bool plain(const std::string &text, const char *others)
{
    return std::all_of(text.begin(), text.end(), [&](unsigned char c) { return isalnum(c) || (c && strchr(others, c)); });
}

bool is_repository(const std::string &source)
{
    const size_t slash = source.find('/');
    return slash != std::string::npos && slash > 0 && slash + 1 < source.size() && source.find('/', slash + 1) == std::string::npos &&
           plain(source, "-_./");
}

bool is_address(const std::string &source)
{
    return (source.starts_with("https://") || source.starts_with("http://")) && !source.ends_with('/') && plain(source, "-_./:~%");
}

} // namespace releases
