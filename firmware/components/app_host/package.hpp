#pragma once

#include <map>
#include <optional>
#include <string>

namespace app_host {

// An app's folder. Only files that its signature covers can be read. Needs a stack in internal RAM.
class Package {
public:
    // Says why not in error, as a sentence for the person
    static std::optional<Package> open(const std::string &folder, const std::string &id, const char *&error);

    // The contents, if they are the ones that were signed
    std::optional<std::string> read(const std::string &file) const;

    // Whether every file is there and unchanged. Files that the signature doesn't cover are removed.
    bool complete_and_clean() const;

    // Who signed what is in the folder, or empty if nobody did properly
    static std::string signer_of(const std::string &folder);

    std::string id, name, version;
    int api = 0;                // Version of bonobos.h it needs
    std::string digest;         // Differs when any file does
    std::string signer;         // See stores.hpp

private:
    std::string _folder;
    std::map<std::string, std::string> _hashes;
};

std::string to_hex(const std::string &data);
std::string sha256_hex(const std::string &data);
std::optional<std::string> read_whole_file(const std::string &path, size_t max_size);

} // namespace app_host
