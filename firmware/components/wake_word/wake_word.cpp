#include "wake_word.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

#include "board_app.h"
#include "cJSON.h"
#include "card_files.hpp"
#include "detector.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "flash_files.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace wake_word {

static const char *TAG = "wake_word";
static constexpr const char *FOLDER = "wakewords";
static constexpr const char *MODEL = ".tflite", *ABOUT = ".json";
static constexpr size_t MAX_MODEL = 512 * 1024, MAX_ABOUT = 8 * 1024;
static constexpr int PROVEN_MS = 10000;
static constexpr uint32_t STACK = 12 * 1024;            // Internal, for flash, and preparing a model needs a lot
static constexpr float FADE = 0.985f;                   // Per 20 ms, so that a person can read how close it was

using card_files::Bytes;

static std::mutex s_mutex;
static std::shared_ptr<Ears> s_ears;
static std::atomic<float> s_closeness;

static std::string built_in_folder()
{
    return std::string(flash_files::ROOT) + "/" + FOLDER;
}

// Not the id of an app, as those don't start with a dot
static std::string in_use_folder()
{
    return std::string(flash_files::ROOT) + "/data/.wakewords";
}

static void run(std::function<void()> job)
{
    static std::mutex one_at_a_time;
    auto *copy = new std::function<void()>(std::move(job));
    if (xTaskCreatePinnedToCore([](void *arg) {
        auto *job = static_cast<std::function<void()> *>(arg);
        {
            std::lock_guard<std::mutex> lock(one_at_a_time);
            (*job)();
        }
        delete job;
        vTaskDelete(nullptr);
    }, "wake_words", STACK, copy, 2, nullptr, 0) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the task");
        delete copy;
    }
}

static Bytes read(const std::string &path, size_t max_size)
{
    Bytes bytes;
    FILE *file = fopen(path.c_str(), "rb");
    if (!file) {
        return bytes;
    }
    struct stat info;
    if (fstat(fileno(file), &info) == 0 && info.st_size > 0 && static_cast<size_t>(info.st_size) <= max_size) {
        const size_t size = info.st_size;
        std::shared_ptr<uint8_t> data(static_cast<uint8_t *>(heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM)),
                                      heap_caps_free);
        if (data && fread(data.get(), 1, size, file) == size) {
            bytes.data = data;
            bytes.size = size;
        }
    }
    fclose(file);
    return bytes;
}

static bool write(const std::string &path, const Bytes &bytes)
{
    const std::string temporary = path + ".new";
    FILE *file = fopen(temporary.c_str(), "wb");
    if (!file) {
        return false;
    }
    const bool written = fwrite(bytes.data.get(), 1, bytes.size, file) == bytes.size;
    return fclose(file) == 0 && written && rename(temporary.c_str(), path.c_str()) == 0;
}

// Ids of the models in a folder of the built-in flash
static std::vector<std::string> models_in(const std::string &folder)
{
    std::vector<std::string> found;
    if (DIR *dir = opendir(folder.c_str())) {
        while (const dirent *entry = readdir(dir)) {
            const std::string name = entry->d_name;
            if (name[0] != '.' && name.size() > strlen(MODEL) && name.ends_with(MODEL)) {
                found.push_back(name.substr(0, name.size() - strlen(MODEL)));
            }
        }
        closedir(dir);
    }
    std::sort(found.begin(), found.end());
    return found;
}

// The .json is optional
static Detector::Model describe(const std::string &id, const Bytes &model, const Bytes &about)
{
    Detector::Model made = {.data = model.data, .size = model.size, .name = card_files::display_name(id + MODEL)};
    cJSON *json = about.data ? cJSON_ParseWithLength(reinterpret_cast<const char *>(about.data.get()), about.size) : nullptr;
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(json, "wake_word"));
    if (name && name[0]) {
        made.name = name;
    }
    const cJSON *micro = cJSON_GetObjectItem(json, "micro");
    const auto number = [&](const char *key, double otherwise) {
        const cJSON *found = cJSON_GetObjectItem(micro, key);
        return cJSON_IsNumber(found) ? found->valuedouble : otherwise;
    };
    made.cutoff = std::clamp(static_cast<float>(number("probability_cutoff", made.cutoff)), 0.1f, 0.999f);
    made.window = std::clamp(static_cast<int>(number("sliding_window_size", made.window)), 1, 50);
    made.memory = static_cast<size_t>(std::clamp(number("tensor_arena_size", 0), 0.0, 512.0 * 1024));
    cJSON_Delete(json);
    return made;
}

class Listening: public Ears {
public:
    explicit Listening(std::vector<std::unique_ptr<Detector>> words): _words(std::move(words)) {}

    void forget() override
    {
        for (auto &word : _words) {
            word->forget();
        }
        s_closeness = 0;
    }

    std::string hear(const int16_t *samples, size_t count) override
    {
        std::string heard;
        int8_t features[FEATURES];
        float closeness = s_closeness * FADE;
        while (count > 0) {
            const size_t before = count;
            if (_features.next(samples, count, features)) {
                for (auto &word : _words) {
                    if (word->hear(features) && heard.empty()) {
                        heard = word->name();
                    }
                    closeness = std::max(closeness, word->closeness());
                }
            }
            if (count == before) {
                break;
            }
        }
        s_closeness = closeness;
        return heard;
    }

private:
    Features _features;
    std::vector<std::unique_ptr<Detector>> _words;
};

// There while new words prove themselves. If the device crashes because of one, the next start finds it.
static std::string trying()
{
    return in_use_folder() + "/.trying";
}

static void try_words()
{
    if (FILE *file = fopen(trying().c_str(), "wb")) {
        fclose(file);
    }
    flash_files::run([] {
        vTaskDelay(pdMS_TO_TICKS(PROVEN_MS));
        unlink(trying().c_str());
    });
}

static void load()
{
    if (!models_in(in_use_folder()).empty()) {
        try_words();
    }
    std::vector<std::unique_ptr<Detector>> words;
    for (const std::string &id : models_in(in_use_folder())) {
        const std::string path = in_use_folder() + "/" + id;
        const Bytes model = read(path + MODEL, MAX_MODEL);
        if (model.data && words.size() < MAX_IN_USE) {
            if (auto word = Detector::create(describe(id, model, read(path + ABOUT, MAX_ABOUT)))) {
                words.push_back(std::move(word));
            }
        }
    }
    ESP_LOGI(TAG, "%u in use", static_cast<unsigned>(words.size()));
    std::shared_ptr<Ears> ears = words.empty() ? nullptr : std::make_shared<Listening>(std::move(words));
    std::lock_guard<std::mutex> lock(s_mutex);
    s_ears = std::move(ears);
    s_closeness = 0;
}

void start()
{
    run([] {
        if (access(trying().c_str(), F_OK) == 0) {
            ESP_LOGW(TAG, "The device stopped right after it started to listen, so no wake word is used");
            for (const std::string &id : models_in(in_use_folder())) {
                unlink((in_use_folder() + "/" + id + MODEL).c_str());
                unlink((in_use_folder() + "/" + id + ABOUT).c_str());
            }
            unlink(trying().c_str());
        }
        load();
    });
}

std::shared_ptr<Ears> ears()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_ears;
}

float closeness()
{
    return s_closeness;
}

void list(std::function<void(std::vector<Word>)> done)
{
    // The card's task can't read the built-in flash, and the other way round it would wait for the card
    card_files::run([done = std::move(done)] {
        std::vector<Word> words;
        for (const std::string &path : card_files::list(FOLDER, {MODEL})) {
            const size_t start = strlen(FOLDER) + 1;
            const std::string id = path.substr(start, path.size() - start - strlen(MODEL));
            const Bytes about = card_files::read(std::string(FOLDER) + "/" + id + ABOUT, MAX_ABOUT);
            words.push_back({.id = id, .name = describe(id, {}, about).name, .on_card = true});
        }
        run([done, words = std::move(words)]() mutable {
            const auto add = [&](const std::string &folder, bool in_use) {
                for (const std::string &id : models_in(folder)) {
                    auto word = std::find_if(words.begin(), words.end(), [&](const Word &known) { return known.id == id; });
                    if (word == words.end()) {
                        const Bytes about = read(folder + "/" + id + ABOUT, MAX_ABOUT);
                        word = words.insert(words.end(), {.id = id, .name = describe(id, {}, about).name});
                    }
                    word->in_use = word->in_use || in_use;
                }
            };
            add(in_use_folder(), true);
            add(built_in_folder(), false);
            std::stable_sort(words.begin(), words.end(), [](const Word &a, const Word &b) {
                return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
            });
            board_display_lock(-1);
            done(std::move(words));
            board_display_unlock();
        });
    });
}

static const char *keep(const Word &word, const Bytes &model, const Bytes &about)
{
    if (!model.data) {
        return "The file can't be read.";
    }
    const std::vector<std::string> now = models_in(in_use_folder());
    if (now.size() >= MAX_IN_USE && std::find(now.begin(), now.end(), word.id) == now.end()) {
        return "Three at most. Turn another one off first.";
    }
    mkdir((std::string(flash_files::ROOT) + "/data").c_str(), 0775);
    mkdir(in_use_folder().c_str(), 0775);
    if (!Detector::create(describe(word.id, model, about))) {
        return "This file isn't a wake word for this device.";
    }
    const std::string path = in_use_folder() + "/" + word.id;
    // The model last, as it is what counts
    unlink((path + ABOUT).c_str());
    if ((about.data && !write(path + ABOUT, about)) || !write(path + MODEL, model)) {
        return "There is no room for it.";
    }
    load();
    return nullptr;
}

void use(const Word &word, bool on, std::function<void(const char *error)> done)
{
    const auto finish = [done = std::move(done)](const char *error) {
        board_display_lock(-1);
        done(error);
        board_display_unlock();
    };
    if (!on) {
        run([word, finish] {
            const std::string path = in_use_folder() + "/" + word.id;
            unlink((path + MODEL).c_str());
            unlink((path + ABOUT).c_str());
            load();
            finish(nullptr);
        });
    } else if (word.on_card) {
        card_files::run([word, finish] {
            const std::string path = std::string(FOLDER) + "/" + word.id;
            const Bytes model = card_files::read(path + MODEL, MAX_MODEL), about = card_files::read(path + ABOUT, MAX_ABOUT);
            run([=] { finish(keep(word, model, about)); });
        });
    } else {
        run([word, finish] {
            const std::string path = built_in_folder() + "/" + word.id;
            finish(keep(word, read(path + MODEL, MAX_MODEL), read(path + ABOUT, MAX_ABOUT)));
        });
    }
}

} // namespace wake_word
