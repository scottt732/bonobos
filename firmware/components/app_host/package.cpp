#include "package.hpp"

#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_secure_boot.h"
#include "psa/crypto.h"
#include "stores.hpp"

// From ESP-IDF's bootloader_support, which has no public function to check with any other key than the firmware's
extern "C" esp_err_t verify_rsa_signature_block(const ets_secure_boot_signature_t *signature, const uint8_t *digest,
                                                const ets_secure_boot_sig_block_t *key_block);

namespace app_host {

static const char *TAG = "app_host";
static constexpr const char *HEADER = "bonobos app 1\n";
static constexpr const char *SIGNATURE = "signature";
static constexpr size_t BLOCK = 4096;               // espsecure fills up to this, then adds one more with the key
static constexpr size_t HASH_CHARS = 64;
static constexpr size_t MAX_FILE = 8 * 1024 * 1024;
static constexpr size_t MAX_SIGNATURE = 64 * 1024;

static std::string sha256(const std::string &data)
{
    std::string hash(32, '\0');
    size_t length = 0;
    psa_crypto_init();
    if (psa_hash_compute(PSA_ALG_SHA_256, reinterpret_cast<const uint8_t *>(data.data()), data.size(),
                         reinterpret_cast<uint8_t *>(hash.data()), hash.size(), &length) != PSA_SUCCESS) {
        return "";
    }
    return hash;
}

std::string to_hex(const std::string &data)
{
    std::string hex;
    char digits[3];
    for (const unsigned char byte : data) {
        snprintf(digits, sizeof(digits), "%02x", byte);
        hex += digits;
    }
    return hex;
}

std::string sha256_hex(const std::string &data)
{
    return to_hex(sha256(data));
}

std::optional<std::string> read_whole_file(const std::string &path, size_t max_size)
{
    struct stat info;
    if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || static_cast<size_t>(info.st_size) > max_size) {
        return std::nullopt;
    }
    std::string data(info.st_size, '\0');
    FILE *file = fopen(path.c_str(), "rb");
    const bool read = file && fread(data.data(), 1, data.size(), file) == data.size();
    if (file) {
        fclose(file);
    }
    return read ? std::optional(std::move(data)) : std::nullopt;
}

namespace {
struct Signed {
    std::string list;           // With its filling
    std::string signer;
};
}

// The signed list of a folder, if the signature is right. Whether to trust the signer is another question.
static std::optional<Signed> read_signed(const std::string &folder)
{
    const auto signature = read_whole_file(folder + "/" + SIGNATURE, MAX_SIGNATURE);
    if (!signature || signature->size() < 2 * BLOCK || signature->size() % BLOCK != 0) {
        return std::nullopt;
    }
    Signed found = {.list = signature->substr(0, signature->size() - BLOCK), .signer = {}};
    const std::string hash = sha256(found.list);
    const auto blocks = std::make_unique<ets_secure_boot_signature_t>();
    memcpy(blocks.get(), signature->data() + found.list.size(), sizeof(blocks->block[0]));
    const ets_secure_boot_sig_block_t &block = blocks->block[0];
    if (hash.empty() || block.magic_byte != ETS_SECURE_BOOT_V2_SIGNATURE_MAGIC || block.version != ESP_SECURE_BOOT_SCHEME ||
            verify_rsa_signature_block(blocks.get(), reinterpret_cast<const uint8_t *>(hash.data()), &block) != ESP_OK) {
        return std::nullopt;
    }
    found.signer = sha256_hex(std::string(reinterpret_cast<const char *>(&block.key), sizeof(block.key)));
    return found;
}

std::string Package::signer_of(const std::string &folder)
{
    const auto found = read_signed(folder);
    return found ? found->signer : "";
}

std::optional<Package> Package::open(const std::string &folder, const std::string &id, const char *&error)
{
    error = "This app is damaged. Install it again.";
    const auto found = read_signed(folder);
    if (!found) {
        return std::nullopt;
    }
    if (!stores::trusted(found->signer)) {
        error = "This app is from a store that isn't allowed on this device.";
        return std::nullopt;
    }

    // Signed, so from here on the contents can be believed
    Package package;
    package._folder = folder;
    package.id = id;
    package.signer = found->signer;
    const std::string text = found->list.substr(0, found->list.find('\xff'));
    if (!text.starts_with(HEADER)) {
        return std::nullopt;
    }
    for (size_t at = strlen(HEADER), end; (end = text.find('\n', at)) != std::string::npos; at = end + 1) {
        const std::string line = text.substr(at, end - at);
        if (line.size() < HASH_CHARS + 2 || line.find("..") != std::string::npos) {
            return std::nullopt;
        }
        package._hashes[line.substr(HASH_CHARS + 1)] = line.substr(0, HASH_CHARS);
    }
    package.digest = sha256_hex(text);

    const auto about = package.read("app.json");
    if (!about) {
        return std::nullopt;
    }
    cJSON *root = cJSON_ParseWithLength(about->data(), about->size());
    const auto text_of = [&](const char *key) -> std::string {
        const char *value = cJSON_GetStringValue(cJSON_GetObjectItem(root, key));
        return value ? value : "";
    };
    package.name = text_of("name");
    package.version = text_of("version");
    const cJSON *api = cJSON_GetObjectItem(root, "api");
    package.api = cJSON_IsNumber(api) ? api->valueint : 0;
    const bool same = text_of("id") == id;
    cJSON_Delete(root);
    if (!same || package.name.empty() || package.api < 1) {
        return std::nullopt;
    }
    error = nullptr;
    return package;
}

std::optional<std::string> Package::read(const std::string &file) const
{
    const auto hash = _hashes.find(file);
    if (hash == _hashes.end()) {
        return std::nullopt;
    }
    auto data = read_whole_file(_folder + "/" + file, MAX_FILE);
    if (!data || sha256_hex(*data) != hash->second) {
        ESP_LOGW(TAG, "%s: %s is missing or was changed", id.c_str(), file.c_str());
        return std::nullopt;
    }
    return data;
}

static void remove_unlisted(const std::string &folder, const std::string &inside,
                            const std::map<std::string, std::string> &listed)
{
    std::map<std::string, bool> found;      // Not changed while reading the folder
    if (DIR *dir = opendir((folder + "/" + inside).c_str())) {
        while (const dirent *entry = readdir(dir)) {
            if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
                found[inside + entry->d_name] = entry->d_type == DT_DIR;
            }
        }
        closedir(dir);
    }
    for (const auto &[path, is_folder] : found) {
        if (is_folder) {
            remove_unlisted(folder, path + "/", listed);
            rmdir((folder + "/" + path).c_str());       // Only works when empty
        } else if (path != SIGNATURE && !listed.contains(path)) {
            unlink((folder + "/" + path).c_str());
        }
    }
}

bool Package::complete_and_clean() const
{
    for (const auto &[file, hash] : _hashes) {
        if (!read(file)) {
            return false;
        }
    }
    remove_unlisted(_folder, "", _hashes);
    return true;
}

} // namespace app_host
