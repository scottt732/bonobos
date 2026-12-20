// Linked into every app: where it starts, and what C++ needs that the loader leaves out.
#include "bonobos.h"

#define HIDDEN __attribute__((visibility("hidden")))

extern "C" {

HIDDEN bos_self_t *bos_self;
HIDDEN void *__dso_handle;

struct Exit {
    void (*run)(void *);
    void *object;
};
static Exit s_exits[64];
static int s_exit_count;

// Destructors of globals, to run when the app is unloaded
HIDDEN int __cxa_atexit(void (*run)(void *), void *object, void *)
{
    if (s_exit_count == sizeof(s_exits) / sizeof(s_exits[0])) {
        return -1;
    }
    s_exits[s_exit_count++] = {run, object};
    return 0;
}

HIDDEN void __cxa_pure_virtual()
{
    __builtin_trap();
}

// The firmware calls this with its own two pointers instead of text
__attribute__((visibility("default"))) int bos_start(int, char **argv)
{
    bos_self = reinterpret_cast<bos_self_t *>(argv[0]);
    *reinterpret_cast<const bos_app_t **>(argv[1]) = &bos_app;
    return 0;
}

} // extern "C"

__attribute__((destructor)) static void run_exits()
{
    while (s_exit_count > 0) {
        const Exit &exit = s_exits[--s_exit_count];
        exit.run(exit.object);
    }
}
