#include "licenses.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <strings.h>

#include "board_app.h"
#include "cJSON.h"
#include "card_files.hpp"
#include "flash_files.hpp"

namespace licenses {

static constexpr const char *ENDING = ".txt";
static constexpr size_t MAX_TEXT = 64 * 1024;
static constexpr size_t MAX_MANIFEST = 16 * 1024;
static constexpr size_t TERMS_WITHIN = 2048;        // Where a license says what it is

static std::string read_file(const std::string &path, size_t max_size)
{
    std::string text;
    if (FILE *file = fopen(path.c_str(), "rb")) {
        char part[512];
        size_t got;
        while (text.size() < max_size && (got = fread(part, 1, std::min(sizeof(part), max_size - text.size()), file))) {
            text.append(part, got);
        }
        fclose(file);
    }
    return text;
}

static std::vector<std::string> names_in(const std::string &folder)
{
    std::vector<std::string> names;
    if (DIR *dir = opendir(folder.c_str())) {
        while (const dirent *entry = readdir(dir)) {
            // macOS leaves "._name" files on cards
            if (entry->d_name[0] != '.') {
                names.push_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    return names;
}

static std::string terms_of(const std::string &text)
{
    // The first that fits, as some texts contain the words of a later one
    static constexpr struct {
        const char *words;
        const char *terms;
    } KNOWN[] = {
        {"SIL OPEN FONT LICENSE", "Open Font License"},
        {"ESPRESSIF MIT", "Espressif MIT License"},
        {"Apache License", "Apache License 2.0"},
        {"CC0 1.0", "Public domain (CC0)"},
        {"Creative Commons", "Creative Commons"},
        {"FREETYPE LICENSES", "FreeType License"},
        {"Boost Software License", "Boost License"},
        {"PNG Reference Library", "libpng License"},
        {"Permission is hereby granted, free of charge", "MIT License"},
        {"MIT License", "MIT License"},
        {"Redistribution and use in source and binary", "BSD License"},
        {"zlib", "zlib License"},
    };
    for (const auto &known : KNOWN) {
        if (text.find(known.words) != std::string::npos) {
            return known.terms;
        }
    }
    return "";
}

static std::string app_name(const std::string &folder, const std::string &id)
{
    const std::string manifest = read_file(folder + "/app.json", MAX_MANIFEST);
    cJSON *root = cJSON_ParseWithLength(manifest.data(), manifest.size());
    const cJSON *name = cJSON_GetObjectItem(root, "name");
    std::string result = cJSON_IsString(name) ? name->valuestring : id;
    cJSON_Delete(root);
    return result;
}

static void add_folder(std::vector<Entry> &entries, const std::string &folder, const std::string &app, bool on_card)
{
    for (const std::string &type : names_in(folder)) {
        for (const std::string &file : names_in(folder + "/" + type)) {
            if (!file.ends_with(ENDING)) {
                continue;
            }
            Entry entry;
            entry.type = type;
            entry.type[0] = toupper(static_cast<unsigned char>(entry.type[0]));
            entry.name = file.substr(0, file.size() - strlen(ENDING));
            entry.path = folder + "/" + type + "/" + file;
            entry.terms = terms_of(read_file(entry.path, TERMS_WITHIN));
            entry.app = app;
            entry.on_card = on_card;
            entries.push_back(std::move(entry));
        }
    }
}

static void add_all(std::vector<Entry> &entries, const std::string &root, bool on_card)
{
    add_folder(entries, root + "/licenses", "", on_card);
    for (const std::string &id : names_in(root + "/apps")) {
        const std::string folder = root + "/apps/" + id;
        add_folder(entries, folder + "/licenses", app_name(folder, id), on_card);
    }
}

void find(std::function<void(std::vector<Entry>)> done)
{
    flash_files::run([done = std::move(done)] {
        std::vector<Entry> entries;
        add_all(entries, flash_files::ROOT, false);
        card_files::run([entries = std::move(entries), done = std::move(done)]() mutable {
            {
                card_files::Hold card;
                if (card) {
                    add_all(entries, card_files::full_path("").substr(0, card_files::full_path("").size() - 1), true);
                }
            }
            std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
                const int by_name = strcasecmp(a.name.c_str(), b.name.c_str());
                return a.type != b.type ? a.type < b.type : by_name ? by_name < 0 : a.app < b.app;
            });
            board_display_lock(-1);
            done(std::move(entries));
            board_display_unlock();
        });
    });
}

/* The files break lines for a wide page; here each paragraph wraps to the screen */
static std::string join_lines(const std::string &text)
{
    std::string result;
    bool joining = false;       // The line before this one was inside a paragraph
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find('\n', start), text.size());
        size_t first = start, last = end;
        while (first < last && isspace(static_cast<unsigned char>(text[first]))) {
            first++;
        }
        while (last > first && isspace(static_cast<unsigned char>(text[last - 1]))) {
            last--;
        }
        start = end + 1;
        const std::string line = text.substr(first, last - first);
        // Rules across the page, and comment marks
        if (line.find_first_not_of("-=*/ ") == std::string::npos) {
            if (joining) {
                result += "\n\n";
            }
            joining = false;
            continue;
        }
        result += joining ? " " + line : line;
        joining = true;
    }
    return result;
}

void read(const Entry &entry, std::function<void(std::string)> done)
{
    auto answer = [done = std::move(done)](const std::string &text) {
        std::string joined = text.empty() ? "This license can't be read." : join_lines(text);
        board_display_lock(-1);
        done(std::move(joined));
        board_display_unlock();
    };
    if (entry.on_card) {
        card_files::run([path = entry.path, answer] {
            std::string text;
            {
                card_files::Hold card;
                if (card) {
                    text = read_file(path, MAX_TEXT);
                }
            }
            answer(text);
        });
    } else {
        flash_files::run([path = entry.path, answer] {
            answer(read_file(path, MAX_TEXT));
        });
    }
}

} // namespace licenses
