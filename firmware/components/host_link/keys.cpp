#include "keys.hpp"

#include <algorithm>

#include "esp_random.h"
#include "nvs.h"
#include "psa/crypto.h"

namespace host_link::keys {

static constexpr const char *SPACE = "computers";
static constexpr size_t KEY_SIZE = 32;
static constexpr size_t MAX_RECORD = KEY_SIZE + 64;

std::string random(size_t size)
{
    std::string bytes(size, '\0');
    esp_fill_random(bytes.data(), bytes.size());
    return bytes;
}

static const uint8_t *data(const std::string &bytes)
{
    return reinterpret_cast<const uint8_t *>(bytes.data());
}

std::string hmac(const std::string &key, const std::string &message)
{
    psa_crypto_init();
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    psa_key_id_t id = 0;
    std::string mac(32, '\0');
    size_t size = 0;
    psa_status_t status = psa_import_key(&attributes, data(key), key.size(), &id);
    if (status == PSA_SUCCESS) {
        status = psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), data(message), message.size(),
                                 reinterpret_cast<uint8_t *>(mac.data()), mac.size(), &size);
        psa_destroy_key(id);
    }
    if (status != PSA_SUCCESS) {
        // Never something a computer could guess
        return random(32);
    }
    return mac;
}

std::string to_hex(const std::string &bytes)
{
    std::string hex;
    for (unsigned char c : bytes) {
        hex += "0123456789abcdef"[c >> 4];
        hex += "0123456789abcdef"[c & 15];
    }
    return hex;
}

std::string from_hex(const std::string &hex)
{
    std::string bytes;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        bytes += static_cast<char>(strtol(hex.substr(i, 2).c_str(), nullptr, 16));
    }
    return bytes;
}

std::optional<std::string> agree(const std::string &theirs, std::string &ours)
{
    psa_crypto_init();
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, 256);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attributes, PSA_ALG_ECDH);
    psa_key_id_t id = 0;
    if (psa_generate_key(&attributes, &id) != PSA_SUCCESS) {
        return std::nullopt;
    }
    ours.assign(65, '\0');
    std::string secret(32, '\0');
    size_t public_size = 0, secret_size = 0;
    const bool ok = psa_export_public_key(id, reinterpret_cast<uint8_t *>(ours.data()), ours.size(),
                                          &public_size) == PSA_SUCCESS &&
                    psa_raw_key_agreement(PSA_ALG_ECDH, id, data(theirs), theirs.size(),
                                          reinterpret_cast<uint8_t *>(secret.data()), secret.size(),
                                          &secret_size) == PSA_SUCCESS;
    psa_destroy_key(id);
    if (!ok || public_size != ours.size() || secret_size != secret.size()) {
        return std::nullopt;
    }
    return hmac(secret, "bonobos computer" + theirs + ours);
}

std::optional<std::string> find(const std::string &id)
{
    nvs_handle_t nvs;
    if (id.empty() || id.size() >= NVS_KEY_NAME_MAX_SIZE || nvs_open(SPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return std::nullopt;
    }
    std::string record(MAX_RECORD, '\0');
    size_t size = record.size();
    const bool found = nvs_get_blob(nvs, id.c_str(), record.data(), &size) == ESP_OK && size >= KEY_SIZE;
    nvs_close(nvs);
    return found ? std::optional(record.substr(0, KEY_SIZE)) : std::nullopt;
}

bool add(const std::string &id, const std::string &name, const std::string &key)
{
    nvs_handle_t nvs;
    if (id.empty() || id.size() >= NVS_KEY_NAME_MAX_SIZE || nvs_open(SPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return false;
    }
    const std::string record = (key + name).substr(0, MAX_RECORD);
    const bool saved = nvs_set_blob(nvs, id.c_str(), record.data(), record.size()) == ESP_OK &&
                       nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    return saved;
}

std::vector<std::string> names()
{
    std::vector<std::string> names;
    nvs_handle_t nvs;
    if (nvs_open(SPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return names;
    }
    nvs_iterator_t it = nullptr;
    for (esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, SPACE, NVS_TYPE_BLOB, &it); err == ESP_OK;
            err = nvs_entry_next(&it)) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        std::string record(MAX_RECORD, '\0');
        size_t size = record.size();
        if (nvs_get_blob(nvs, info.key, record.data(), &size) == ESP_OK && size >= KEY_SIZE) {
            names.push_back(record.substr(KEY_SIZE, size - KEY_SIZE));
        }
    }
    nvs_release_iterator(it);
    nvs_close(nvs);
    std::sort(names.begin(), names.end());
    return names;
}

void forget_all()
{
    nvs_handle_t nvs;
    if (nvs_open(SPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_erase_all(nvs);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
}

} // namespace host_link::keys
