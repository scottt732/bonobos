#include "session.hpp"

#include "host_link.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <dirent.h>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>

#include "app_host.hpp"
#include "cJSON.h"
#include "tether.hpp"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "flash_files.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keys.hpp"
#include "notice.hpp"
#include "os_config.hpp"
#include "log_keeper.hpp"
#include "stores.hpp"
#include "updater.hpp"
#include "xlinx_link.hpp"
#include "xlinx_settings.hpp"

namespace host_link {

static const char *TAG = "host_link";
static constexpr int64_t DAMAGED_US = 500 * 1000;       // When the rest of a message is not coming
static constexpr int RESTART_MS = 1500;
static constexpr int RECEIVE_PERCENT = 70;              // Of installing firmware; saving is the rest
static constexpr size_t MAX_FILE = 8 * 1024 * 1024;
static constexpr size_t MAX_NAME = 40;
static constexpr size_t SPARE_SPACE = 64 * 1024;
static constexpr size_t SIGNATURE = 16;
static constexpr const char *INCOMING = "/incoming.tmp";

static std::atomic<const void *> s_user;                // The session in use, as only one can be

static std::string checksum(const std::string &message)
{
    const uint32_t crc = esp_rom_crc32_le(0, reinterpret_cast<const uint8_t *>(message.data()), message.size());
    return std::string(reinterpret_cast<const char *>(&crc), sizeof(crc));
}

static std::string on_flash(const std::string &path)
{
    return std::string(flash_files::ROOT) + "/" + path;
}

namespace {

class Session {
public:
    Session(Connection &connection, const Shared &shared): _connection(connection), _shared(shared) {}
    ~Session()
    {
        end();
    }
    void run();

private:
    Connection &_connection;
    const Shared &_shared;
    Parser _parser{checksum, 4};
    Tagger _out = checksum;
    bool _active = false;
    bool _trusted = false;
    bool _noticed = false;              // A notice that has to be taken down again
    bool _tethered = false;             // The computer shares its network
    std::string _title, _text;
    int _percent = -2;
    std::string _nonce;
    std::string _next_key;              // From after the reply
    uint32_t _sent = 0, _received = 0;  // Signed messages, so that none can be repeated or left out
    uint32_t _last_number = 0;          // Of the last request, which may be repeated
    std::string _last_reply;
    uint32_t _open_number = 0;          // Of the request that is being done
    bool _unanswered = false;           // Nobody waited for the answer to its question

    std::unique_ptr<char[]> _buffer;
    int64_t _heard = 0;
    bool _gone = false;                 // The connection ended
    std::deque<Frame> _later;           // What came while a question was open

    std::unique_ptr<uint8_t, decltype(&heap_caps_free)> _data{nullptr, heap_caps_free};
    size_t _size = 0, _have = 0;
    uint32_t _crc = 0;
    bool _asked_again = false;
    bool _firmware = false;
    std::string _path;
    int _from = 0, _to = 100;

    bool begin();
    void end();
    void send(const Frame &frame);
    void lost();
    void fail(const char *why);
    void sign(const std::string &key);
    using Take = std::function<void(const Frame &)>;
    bool listen(const Take &take);
    void take(const Frame &frame);
    enum class Answer { Yes, No, Gone };
    Answer ask(const std::string &title, const std::string &text);
    static const char *refused(Answer answer, const char *no)
    {
        return answer == Answer::Yes ? nullptr : answer == Answer::No ? no : "Nobody answered on the device.";
    }
    void request(const Frame &frame);
    const char *handle(const std::string &what, const cJSON *in, cJSON *out);
    void piece(const Frame &frame);
    void acknowledge(bool again);
    void drop_data();

    const char *hello(const cJSON *in, cJSON *out);
    const char *pair(const cJSON *in, cJSON *out);
    const char *allow_store(const std::string &key, const cJSON *in);
    const char *list(cJSON *out);
    const char *receive(const cJSON *in, bool firmware);
    const char *commit();
    const char *save_file();
    void progress(int percent);
    void show(bool can_stop);
};

std::string text_of(const cJSON *in, const char *name, const char *otherwise = "")
{
    const cJSON *item = cJSON_GetObjectItem(in, name);
    return cJSON_IsString(item) ? item->valuestring : otherwise;
}

double number_of(const cJSON *in, const char *name, double otherwise)
{
    const cJSON *item = cJSON_GetObjectItem(in, name);
    return cJSON_IsNumber(item) ? item->valuedouble : otherwise;
}

bool Session::begin()
{
    if (!_active) {
        const void *nobody = nullptr;
        if (!s_user.compare_exchange_strong(nobody, this)) {
            return false;
        }
        _active = true;
        _connection.in_use(true);
    }
    return true;
}

void Session::end()
{
    drop_data();
    if (_tethered) {
        _tethered = false;
        tether::stop();
    }
    _noticed = false;
    _title.clear();
    _text.clear();
    _percent = -2;
    if (_active) {
        _active = false;
        s_user = nullptr;
        _connection.in_use(false);
    }
}

void Session::drop_data()
{
    _data.reset();
    _size = _have = 0;
}

void Session::send(const Frame &frame)
{
    // Each message in one call, as tethering writes from another task and the cable's driver keeps calls apart
    _connection.write(encode(frame, _out));
}

// Something went wrong that the user should know about, if they were told that anything was going on
void Session::fail(const char *why)
{
    if (_noticed) {
        notice::show({.kind = notice::Kind::Problem, .title = "Not finished", .text = why});
    }
    end();
}

void Session::lost()
{
    if (_active) {
        ESP_LOGW(TAG, "The computer went away");
        fail("The connection to the computer was lost. Nothing was left half installed.");
    }
}

void Session::sign(const std::string &key)
{
    _sent = _received = 0;
    auto tagger = [](const std::string &key, char direction, uint32_t count, const std::string &message) {
        std::string all(1, direction);
        all.append(reinterpret_cast<const char *>(&count), sizeof(count));
        return keys::hmac(key, all + message).substr(0, SIGNATURE);
    };
    _out = [ =, this](const std::string &message) {
        return tagger(key, 'k', _sent++, message);
    };
    _parser.set_tagger([ =, this](const std::string &message) {
        return tagger(key, 'c', _received++, message);
    }, SIGNATURE);
    _trusted = true;
}

// Waits a moment and hands on what came. False once the computer is gone, which over the cable is only so until it is back.
bool Session::listen(const Take &take)
{
    static constexpr size_t READ = 8 * 1024;
    if (!_buffer) {
        _buffer = std::make_unique<char[]>(READ);
    }
    const int got = _connection.read(_buffer.get(), READ);
    const int64_t now = esp_timer_get_time();
    if (got < 0) {
        _gone = true;
        lost();
        return false;
    }
    if (got == 0) {
        if (now - _heard > DAMAGED_US && _connection.is_cable()) {
            _parser.clear();
        }
        if (now - _heard > _connection.patience_s() * 1000000LL) {
            _heard = now;
            _gone = !_connection.is_cable();
            lost();
            return false;
        }
    } else {
        _parser.feed(_buffer.get(), got);
    }
    Frame frame;
    for (Parser::Result result; (result = _parser.next(frame)) != Parser::Result::Nothing;) {
        _heard = esp_timer_get_time();
        if (result == Parser::Result::Damaged) {
            if (!_connection.is_cable()) {
                ESP_LOGW(TAG, "Refused a message that was not signed by an allowed computer");
                _gone = true;
                lost();
                return false;
            }
            if (_size) {
                acknowledge(true);
            }
        } else {
            take(frame);
            if (_gone) {
                return false;
            }
        }
        _heard = esp_timer_get_time();      // Some take long
    }
    return true;
}

void Session::take(const Frame &frame)
{
    if (frame.type == 'R') {
        request(frame);
    } else if (frame.type == 'D' && _size) {
        piece(frame);
    } else if (frame.type == 'N' && _tethered) {
        tether::receive(frame.payload);
    }
}

void Session::run()
{
    _heard = esp_timer_get_time();
    while (!_gone) {
        listen([this](const Frame &frame) {
            take(frame);
            while (!_later.empty() && !_gone) {
                const Frame next = std::move(_later.front());
                _later.pop_front();
                take(next);
            }
        });
        // The last few seconds of a file that is being saved can't be stopped any more
        if (_active && _noticed && notice::answer() == notice::Answer::No) {
            ESP_LOGI(TAG, "Cancelled");
            send({.type = 'x', .payload = "Cancelled on the device."});
            notice::hide();
            end();
        }
    }
}

// Stays until the person has answered, or nobody waits for the answer any more: the connection ended, or the computer goes on
// with something else. The computer repeats its request meanwhile, and hears that it is still open.
Session::Answer Session::ask(const std::string &title, const std::string &text)
{
    const bool noticed = _noticed;
    notice::show({.kind = notice::Kind::Question, .title = title, .text = text});
    while (true) {
        const notice::Answer answer = notice::answer();
        if (answer != notice::Answer::None) {
            return answer == notice::Answer::Yes ? Answer::Yes : Answer::No;
        }
        const bool here = listen([this](const Frame &frame) {
            if (frame.type != 'R') {
                take(frame);
            } else if (frame.number == _open_number && _later.empty()) {
                send({.type = 'w', .number = frame.number, .payload = {}});
            } else {
                _later.push_back(frame);
            }
        });
        if (!here || !_later.empty()) {
            ESP_LOGW(TAG, "Nobody waits for the answer any more");
            if (!noticed || here) {
                notice::hide();         // Else it says already that the connection was lost
            }
            _unanswered = true;
            return Answer::Gone;
        }
    }
}

void Session::request(const Frame &frame)
{
    if (frame.number == _last_number) {
        send({.type = 'r', .number = frame.number, .payload = _last_reply});
        return;
    }
    _open_number = frame.number;
    cJSON *in = cJSON_ParseWithLength(frame.payload.data(), frame.payload.size());
    cJSON *out = cJSON_CreateObject();
    const std::string what = text_of(in, "do");
    const char *error = !begin() ? "The device is busy with something else. Try again in a minute." : handle(what, in, out);
    if (error) {
        cJSON_AddStringToObject(out, "error", error);
    }
    char *json = cJSON_PrintUnformatted(out);
    const std::string reply = json ? json : "{}";
    cJSON_free(json);
    cJSON_Delete(in);
    cJSON_Delete(out);
    if (_unanswered) {
        _unanswered = false;
        return;         // Not done, so it may ask again
    }
    _last_number = frame.number;
    _last_reply = reply;
    send({.type = 'r', .number = frame.number, .payload = reply});
    if (!_next_key.empty()) {
        sign(_next_key);
        _next_key.clear();
    }
    if (error) {
        ESP_LOGW(TAG, "%s: %s", what.c_str(), error);
        if (what == "commit") {
            drop_data();
        }
    } else if (what == "restart") {
        vTaskDelay(pdMS_TO_TICKS(RESTART_MS));
        esp_restart();
    } else if (what == "done" || what == "service") {
        end();
    }
}

const char *Session::handle(const std::string &what, const cJSON *in, cJSON *out)
{
    if (what == "hello") {
        return hello(in, out);
    }
    if (what == "pair" && !_connection.is_cable()) {
        return pair(in, out);
    }
    if (!_trusted && !_connection.is_cable()) {
        return "This computer is not allowed yet.";
    }
    if (what == "ping") {
        return nullptr;
    }
    if (what == "tether") {
        // Repeated by the computer, so that it also comes back after a restart of the device
        if (!_connection.is_cable()) {
            return "The computer's network is only shared over the cable.";
        }
        _tethered = tether::start([this](const std::string &packet) {
            _connection.write(encode({.type = 'N', .payload = packet}, checksum));
        });
        return _tethered ? nullptr : "There is not enough memory for the computer's network.";
    }
    if (what == "log") {
        static constexpr size_t PART = 8 * 1024;
        const cJSON *wanted = cJSON_GetObjectItem(in, "from");
        uint32_t from = cJSON_IsNumber(wanted) ? static_cast<uint32_t>(wanted->valuedouble) : 0;
        const std::string text = log_keeper::read(from, PART);
        cJSON_AddStringToObject(out, "text", text.c_str());
        cJSON_AddNumberToObject(out, "next", from);
        return nullptr;
    }
    if (what == "list") {
        return list(out);
    }
    if (what == "commit") {
        return commit();
    }
    if (what == "done") {
        const std::string title = text_of(in, "title"), error = text_of(in, "error");
        if (!error.empty() && _noticed) {
            notice::show({.kind = notice::Kind::Problem, .title = "Not finished", .text = error});
        } else if (!title.empty() && _noticed) {
            notice::show({.kind = notice::Kind::Done, .title = title, .text = text_of(in, "text")});
        } else if (_noticed) {
            notice::hide();
        }
        return nullptr;
    }

    if (what == "config") {
        // Only for xlinx, which uses them from the next start
        const std::string key = text_of(in, "key");
        if (!xlinx_link::allowed_key(key)) {
            return "That setting can't be changed.";
        }
        if (key == "xlinx.password" && !text_of(in, "value").empty() && !_connection.is_cable()) {
            return "The broker's password is only taken over the cable.";       // What is sent over Wi-Fi isn't secret
        }
        return os_config::set(key.c_str(), text_of(in, "value")) ? nullptr : "The setting could not be saved.";
    }

    if (what == "xlinx") {
        // The engine on that computer. All of it or nothing: a new password must never go to an old broker.
        if (!_connection.is_cable()) {
            return "A login is only taken over the cable.";
        }
        const auto settings = xlinx_link::handed([in](const char *key) { return std::optional(text_of(in, key)); });
        if (!settings) {
            return "That isn't a whole login.";
        }
        return os_config::set_all(*settings) ? nullptr : "The settings could not be saved.";
    }

    // The rest covers the screen
    if (const char *busy = _noticed ? nullptr : _shared.busy()) {
        return busy;
    }
    if (what == "show") {
        _title = text_of(in, "title");
        _text = text_of(in, "text");
        _percent = static_cast<int>(number_of(in, "percent", -1));
        show(cJSON_IsTrue(cJSON_GetObjectItem(in, "can_stop")));
        return nullptr;
    }
    if (what == "put" || what == "firmware") {
        return receive(in, what == "firmware");
    }
    if (what == "remove") {
        const std::string path = text_of(in, "path");
        if (!allowed_path(path)) {
            return "That file can't be changed.";
        }
        // An empty folder goes with its last file
        if (unlink(on_flash(path).c_str()) != 0) {
            return "The file could not be removed.";
        }
        rmdir(on_flash(path.substr(0, path.rfind('/'))).c_str());
        return nullptr;
    }
    if (what == "app") {
        // After its files arrived in apps/.new-<id>
        const std::string id = text_of(in, "id");
        if (!app_host::valid_id(id)) {
            return "That app has no proper name.";
        }
        if (const char *error = allow_store(app_host::stranger(id), in)) {
            return error;
        }
        return app_host::install(id);
    }
    if (what == "store") {
        return allow_store(text_of(in, "key"), in);
    }
    if (what == "service") {
        notice::show({.kind = notice::Kind::Service, .title = "In use by a computer",
                      .text = "This screen won't change until it's done. Keep it plugged in."});
        return nullptr;
    }
    if (what == "restart") {
        _title = "Restarting";
        _text = "Back in a few seconds.";
        _percent = -1;
        show(false);
        return nullptr;
    }
    return "The device's firmware is too old for that.";
}

const char *Session::hello(const cJSON *in, cJSON *out)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_BASE);
    cJSON_AddStringToObject(out, "device", keys::to_hex(std::string(reinterpret_cast<char *>(mac), 6)).c_str());
    cJSON_AddNumberToObject(out, "protocol", 1);
    cJSON_AddNumberToObject(out, "api", app_host::api());
    cJSON_AddNumberToObject(out, "window", _connection.window());
    if (_connection.is_cable()) {
        cJSON *xlinx = cJSON_AddObjectToObject(out, "xlinx");
        cJSON_AddStringToObject(xlinx, "id", xlinx_link::own_id().c_str());
        cJSON_AddStringToObject(xlinx, "broker", xlinx_link::broker().c_str());
    } else {
        const auto key = _trusted ? std::nullopt : keys::find(text_of(in, "id"));
        cJSON_AddBoolToObject(out, "known", key.has_value());
        if (key) {
            _nonce = keys::to_hex(keys::random(16));
            cJSON_AddStringToObject(out, "nonce", _nonce.c_str());
            _next_key = keys::hmac(*key, _nonce + text_of(in, "nonce"));
        }
    }
    const esp_app_desc_t *app = esp_app_get_description();
    cJSON_AddStringToObject(out, "version", app->version);
    const std::string sha(reinterpret_cast<const char *>(app->app_elf_sha256), sizeof(app->app_elf_sha256));
    cJSON_AddStringToObject(out, "build", keys::to_hex(sha).c_str());
    return nullptr;
}

// Null when the key is empty or already allowed, or was now
const char *Session::allow_store(const std::string &key, const cJSON *in)
{
    if (key.empty()) {
        return nullptr;
    }
    const std::string name = text_of(in, "store", "another store").substr(0, MAX_NAME);
    const std::string repository = text_of(in, "repository");
    if (!stores::valid({.key = key, .name = name, .repository = repository})) {
        return "That is not a store.";
    }
    if (stores::trusted(key)) {
        return repository.empty() || stores::set_repository(key, repository) ? nullptr : "That store can't be changed.";
    }
    if (const char *error = refused(ask("Allow " + name + "?", "Its apps can use everything on this device, also your Wi-Fi "
                                        "password and Home Assistant. Code: " + stores::code(key)),
                                    "The store was not allowed on the device.")) {
        return error;
    }
    if (!stores::add({.key = key, .name = name, .repository = repository})) {
        return "The device could not remember this store.";
    }
    show(false);
    return nullptr;
}

const char *Session::pair(const cJSON *in, cJSON *out)
{
    if (!_shared.pairing()) {
        return "Open Settings > System > Update on the device, then try again.";
    }
    const std::string id = text_of(in, "id");
    const std::string name = text_of(in, "name", "A computer").substr(0, MAX_NAME);
    std::string ours;
    const auto key = keys::agree(keys::from_hex(text_of(in, "public")), ours);
    if (!key || id.empty()) {
        return "The device could not agree on a key.";
    }
    const Answer answer = ask("Allow " + name + "?", "It could install files and updates over Wi-Fi from now on.");
    notice::hide();
    if (const char *error = refused(answer, "It was not allowed on the device.")) {
        return error;
    }
    if (!keys::add(id, name, *key)) {
        return "The device could not remember this computer.";
    }
    ESP_LOGI(TAG, "Allowed a new computer");
    cJSON_AddStringToObject(out, "public", keys::to_hex(ours).c_str());
    return nullptr;
}

void add_files(cJSON *files, const std::string &folder, char *buffer, size_t size)
{
    DIR *dir = opendir(on_flash(folder).c_str());
    if (!dir) {
        return;
    }
    while (const dirent *entry = readdir(dir)) {
        const std::string path = folder + "/" + entry->d_name;
        if (entry->d_name[0] == '.') {
            continue;
        }
        if (entry->d_type == DT_DIR) {
            add_files(files, path, buffer, size);
        } else if (FILE *file = fopen(on_flash(path).c_str(), "rb")) {
            uint32_t crc = 0, total = 0;
            while (const size_t got = fread(buffer, 1, size, file)) {
                crc = esp_rom_crc32_le(crc, reinterpret_cast<uint8_t *>(buffer), got);
                total += got;
            }
            fclose(file);
            cJSON *about = cJSON_AddArrayToObject(files, path.c_str());
            cJSON_AddItemToArray(about, cJSON_CreateNumber(total));
            cJSON_AddItemToArray(about, cJSON_CreateNumber(crc));
        }
    }
    closedir(dir);
}

const char *Session::list(cJSON *out)
{
    size_t total = 0, used = 0;
    if (esp_littlefs_info("apps", &total, &used) != ESP_OK) {
        return "The device's app flash can't be read. It needs a full install by cable.";
    }
    cJSON_AddNumberToObject(out, "free", total - used);
    static constexpr size_t READ = 16 * 1024;
    auto buffer = std::make_unique<char[]>(READ);
    cJSON *files = cJSON_AddObjectToObject(out, "files");
    cJSON *folders = cJSON_AddArrayToObject(out, "folders");
    for (const char *folder : {"fonts", "licenses", "wakewords"}) {
        cJSON_AddItemToArray(folders, cJSON_CreateString(folder));
        add_files(files, folder, buffer.get(), READ);
    }
    cJSON *apps = cJSON_AddObjectToObject(out, "apps");
    for (const auto &[id, digest] : app_host::installed()) {
        cJSON_AddStringToObject(apps, id.c_str(), digest.c_str());
    }
    return nullptr;
}

void Session::show(bool can_stop)
{
    _noticed = true;
    notice::show({.kind = notice::Kind::Working, .title = _title, .text = _text, .percent = _percent,
                  .can_stop = can_stop});
}

void Session::progress(int percent)
{
    percent = _from + (_to - _from) * percent / 100;
    if (percent != _percent) {
        _percent = percent;
        show(true);
    }
}

const char *Session::receive(const cJSON *in, bool firmware)
{
    drop_data();
    _path = text_of(in, "path");
    const double size = number_of(in, "size", 0);
    if (!firmware && !allowed_path(_path)) {
        return "That file can't be changed.";
    }
    size_t total = 0, used = 0;
    esp_littlefs_info("apps", &total, &used);
    if (size < 1 || size > (firmware ? updater::max_size() : MAX_FILE)) {
        return "The file is empty or too big.";
    }
    if (!firmware && size + SPARE_SPACE > total - used) {
        return "The device is full.";
    }
    _data.reset(static_cast<uint8_t *>(heap_caps_malloc(static_cast<size_t>(size), MALLOC_CAP_SPIRAM)));
    if (!_data) {
        return "The device is out of memory. Restart it and try again.";
    }
    if (firmware || !_path.starts_with("apps/")) {
        _shared.before_change();
    }
    _size = static_cast<size_t>(size);
    _have = 0;
    _asked_again = false;
    _crc = static_cast<uint32_t>(number_of(in, "crc", 0));
    _firmware = firmware;
    _from = static_cast<int>(number_of(in, "from", 0));
    _to = static_cast<int>(number_of(in, "to", 100));
    if (_title.empty()) {
        _title = "Installing";
    }
    progress(0);
    return nullptr;
}

void Session::acknowledge(bool again)
{
    // One request is enough: what was already on its way still arrives out of order
    if (!again || !_asked_again) {
        send({.type = 'a', .flags = again, .number = static_cast<uint32_t>(_have), .payload = {}});
    }
    _asked_again = again;
}

void Session::piece(const Frame &frame)
{
    if (frame.number != _have || frame.payload.size() > _size - _have) {
        // Flagged when the computer starts over by itself, having heard nothing
        _asked_again = _asked_again && !frame.flags;
        acknowledge(true);
        return;
    }
    memcpy(_data.get() + _have, frame.payload.data(), frame.payload.size());
    const size_t before = _have, every = _connection.acknowledge_every();
    _have += frame.payload.size();
    if (_have == _size || before / every != _have / every) {
        acknowledge(false);
    }
    progress(static_cast<int>(100ULL * _have / _size) * (_firmware ? RECEIVE_PERCENT : 100) / 100);
}

const char *Session::commit()
{
    if (!_size || _have != _size || esp_rom_crc32_le(0, _data.get(), _size) != _crc) {
        return "The file did not arrive in one piece.";
    }
    if (!_firmware) {
        const char *error = save_file();
        drop_data();
        return error;
    }
    const char *error = updater::save(_data.get(), _size, [this](int percent) {
        progress(RECEIVE_PERCENT + percent * (100 - RECEIVE_PERCENT) / 100);
        return notice::answer() != notice::Answer::No;
    });
    drop_data();
    if (!error) {
        show(false);
    }
    return error;
}

const char *Session::save_file()
{
    for (size_t at = 0; (at = _path.find('/', at)) != std::string::npos; at++) {
        mkdir(on_flash(_path.substr(0, at)).c_str(), 0775);
    }
    const std::string incoming = std::string(flash_files::ROOT) + INCOMING;
    FILE *file = fopen(incoming.c_str(), "wb");
    bool saved = file && fwrite(_data.get(), 1, _size, file) == _size;
    if (file) {
        saved = fclose(file) == 0 && saved;
    }
    if (!saved || rename(incoming.c_str(), on_flash(_path).c_str()) != 0) {
        unlink(incoming.c_str());
        return "The file could not be saved.";
    }
    return nullptr;
}

} // namespace

static const char s_someone_else = 0;

bool claim()
{
    const void *nobody = nullptr;
    return s_user.compare_exchange_strong(nobody, &s_someone_else);
}

void release()
{
    const void *us = &s_someone_else;
    s_user.compare_exchange_strong(us, nullptr);
}

void serve(Connection &connection, const Shared &shared)
{
    Session(connection, shared).run();
}

} // namespace host_link
