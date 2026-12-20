#include "program.hpp"

#include <cerrno>

#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mmu_map.h"
#include "misc/lv_timer_private.h"

extern const struct esp_elfsym app_exports[];

static const char *TAG = "app_host";

// PSRAM from the heap is locked as data until the next restart, which also keeps the firmware's code
// there read-only. So an app gets whole pages, mapped a second time at addresses that may run code. Only
// those addresses are used, or the cache would hold two versions of the same memory.
namespace {
struct Pages {
    void *run = nullptr;
    void *heap = nullptr;
    size_t size = 0;
};
Pages s_pages[8];
}

static constexpr int WRITE_BACK = ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE;

extern "C" void *__real_esp_elf_malloc(uint32_t size, bool exec);
extern "C" void __real_esp_elf_free(void *memory);

extern "C" void *__wrap_esp_elf_malloc(uint32_t wanted, bool exec)
{
    if (!exec) {
        return __real_esp_elf_malloc(wanted, exec);
    }
    Pages *free_slot = nullptr;
    for (Pages &pages : s_pages) {
        free_slot = pages.run ? free_slot : &pages;
    }
    if (!free_slot) {
        ESP_LOGE(TAG, "Too many apps are loaded");
        return nullptr;
    }
    const size_t size = (wanted + CONFIG_MMU_PAGE_SIZE - 1) / CONFIG_MMU_PAGE_SIZE * CONFIG_MMU_PAGE_SIZE;
    void *heap = heap_caps_aligned_alloc(CONFIG_MMU_PAGE_SIZE, size, MALLOC_CAP_SPIRAM);
    if (!heap) {
        return nullptr;
    }
    void *run = nullptr;
    esp_paddr_t address;
    mmu_target_t target;
    esp_err_t err = esp_cache_msync(heap, size, WRITE_BACK);
    if (err == ESP_OK) {
        err = esp_mmu_vaddr_to_paddr(heap, &address, &target);
    }
    if (err == ESP_OK) {
        // The loader also writes there. ESP-IDF won't call memory both, but the chip allows it.
        err = esp_mmu_map(address, size, target,
                          static_cast<mmu_mem_caps_t>(MMU_MEM_CAP_EXEC | MMU_MEM_CAP_READ | MMU_MEM_CAP_32BIT),
                          ESP_MMU_MMAP_FLAG_PADDR_SHARED, &run);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No memory to run code in: %s", esp_err_to_name(err));
        heap_caps_free(heap);
        return nullptr;
    }
    *free_slot = {run, heap, size};
    return run;
}

extern "C" void __wrap_esp_elf_free(void *memory)
{
    for (Pages &pages : s_pages) {
        if (memory && pages.run == memory) {
            esp_cache_msync(pages.run, pages.size, WRITE_BACK);
            ESP_ERROR_CHECK_WITHOUT_ABORT(esp_mmu_unmap(pages.run));
            heap_caps_free(pages.heap);
            pages = {};
            return;
        }
    }
    __real_esp_elf_free(memory);
}

namespace app_host {

std::unique_ptr<Program> Program::load(const std::string &file, bos_self_t *self, const char *&error)
{
    static const esp_err_t s_registered = esp_elf_register_symbol(app_exports);
    ESP_ERROR_CHECK_WITHOUT_ABORT(s_registered);

    error = "This app could not be started.";
    std::unique_ptr<Program> program(new Program);
    esp_elf_init(&program->_elf);
    const int result = esp_elf_relocate(&program->_elf, reinterpret_cast<const uint8_t *>(file.data()), file.size());
    if (result != 0) {
        ESP_LOGE(TAG, "Not loaded: %d", result);
        error = result == -ENOSYS ? "This app needs newer firmware." :
                result == -ENOMEM ? "Not enough memory. Close another app." : error;
        return nullptr;
    }
    program->_start = esp_elf_runtime_base(&program->_elf);
    for (const Pages &pages : s_pages) {
        if (program->_start >= reinterpret_cast<uintptr_t>(pages.run) &&
                program->_start < reinterpret_cast<uintptr_t>(pages.run) + pages.size) {
            program->_size = pages.size;
        }
    }
    char *given[] = {reinterpret_cast<char *>(self), reinterpret_cast<char *>(&program->_app)};
    if (esp_elf_request(&program->_elf, 0, 2, given) != 0 || !program->_app) {
        return nullptr;
    }
    ESP_LOGI(TAG, "Loaded at 0x%x, %u KB", static_cast<unsigned>(program->_start),
             static_cast<unsigned>(program->_size / 1024));      // For looking up a crash
    error = nullptr;
    return program;
}

Program::~Program()
{
    // A timer that the app forgot would call code that is gone
    for (lv_timer_t *timer = lv_timer_get_next(nullptr); timer;) {
        lv_timer_t *next = lv_timer_get_next(timer);
        const auto code = reinterpret_cast<uintptr_t>(timer->timer_cb);
        if (code >= _start && code < _start + _size) {
            ESP_LOGW(TAG, "The app left a timer behind");
            lv_timer_delete(timer);
        }
        timer = next;
    }
    esp_elf_deinit(&_elf);
}

} // namespace app_host
