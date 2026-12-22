// Checks what the device makes of a release before it downloads any of it
#include "../release.hpp"

#include <cstdio>

using namespace releases;

static int failures = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); failures++; } } while (0)

static const std::string H(64, 'a'), BOARD = "bonobos firmware 1\nboard knob\n",
                         START = BOARD + "version v0.3.0\nsize 6000000\n";

int main()
{
    const auto version = read_version("v0.2.0-24-g40ec498");
    CHECK(version && version->minor == 2 && version->commits == 24);
    CHECK(read_version("0.3.1") && read_version("v0.3.1-dirty") && read_version("v0.3.1-2-gabc-dirty"));
    for (const char *wrong : {"", "v", "40ec498", "v1.2", "v1.2.", "v1.2.3x", "v1.2.3-4", "v1.2.3-rc1", "v1234567890.0.0"}) {
        CHECK(!read_version(wrong));
    }
    CHECK(newer("v0.3.0", "v0.2.0-24-g40ec498"));
    CHECK(newer("v0.2.0-25-gaaa", "v0.2.0-24-gbbb"));
    CHECK(newer("v0.10.0", "v0.9.9") && newer("v1.0.0", "v0.99.99-9-ga"));
    CHECK(!newer("v0.2.0-24-gaaa", "v0.2.0-24-gbbb"));      // Two branches: neither is newer
    CHECK(!newer("v0.2.0", "v0.2.0-24-g40ec498"));
    CHECK(!newer("v0.3.0", "40ec498") && !newer("40ec498", "v0.3.0"));

    auto release = read_list(START + H + " bonobos.bin\n" + H + " files/fonts/DM Serif Display.ttf\n" +
                             H + " files/wakewords/hey_jarvis.tflite\n", "knob");
    CHECK(release && release->firmware.hash == H && release->files.size() == 2);
    CHECK(release && release->files[0].path == "fonts/DM Serif Display.ttf");
    CHECK(release && release->version == "v0.3.0" && release->size == 6000000 && release->notes.empty());
    release = read_list(START + "note Two\nnote lines\n" + H + " bonobos.bin\n", "knob");
    CHECK(release && release->notes == "Two\nlines" && release->files.empty());
    for (const char *wrong : {"", "version v0.3.0\n", "size 5\n", "version x\nsize 5\n", "version v0.3.0\nsize 5x\n", "version v0.3.0\nsize -5\n"}) {
        CHECK(!read_list(BOARD + wrong + H + " bonobos.bin\n", "knob"));
    }
    CHECK(!read_list(START + "note a\x1b\n" + H + " bonobos.bin\n", "knob"));
    CHECK(!read_list(START + "note " + std::string(601, 'n') + "\n" + H + " bonobos.bin\n", "knob"));

    CHECK(!read_list(START + H + " bonobos.bin\n", "other"));                   // Another board
    CHECK(!read_list(START + H + " bonobos.bin\n", "kno") && !read_list(START + H + " bonobos.bin\n", ""));
    CHECK(!read_list("bonobos app 1\n" + H + " bonobos.bin\n", "knob"));        // An app, signed with the same key
    CHECK(!read_list(START + H + " files/fonts/a.ttf\n", "knob"));              // No firmware
    CHECK(!read_list(START + H + " bonobos.bin", "knob"));                      // Cut off
    CHECK(!read_list(START + std::string(64, 'x') + " bonobos.bin\n", "knob"));
    CHECK(!read_list(START + "\n", "knob") && !read_list("", "knob"));
    for (const char *path : {"files/stores.json", "files/apps/x/app.so", "files/data/x/settings.json", "files/fonts/../stores.json",
                             "files/fonts/", "files/fonts//a", "files/fonts/.new", "files//fonts/a", "other.bin", "files/fonts/a\\b"}) {
        CHECK(!read_list(START + H + " bonobos.bin\n" + H + " " + path + "\n", "knob"));
    }

    CHECK(replaceable("fonts/a.ttf") && replaceable("licenses/software/b.txt"));
    CHECK(!replaceable("wakewords/mine.tflite") && !replaceable("config.json") && !replaceable("apps/x/app.so"));

    CHECK(is_repository("someone/bonobos-marketplace") && !is_repository("https://example.com/x"));
    CHECK(!is_repository("someone") && !is_repository("/x") && !is_repository("x/") && !is_repository("a/b/c") && !is_repository("a/b c"));
    CHECK(is_address("https://example.com/firmware") && is_address("http://192.168.1.2:8000"));
    CHECK(!is_address("https://example.com/") && !is_address("ftp://example.com") && !is_address("https://a b"));

    if (failures) {
        return 1;
    }
    std::puts("release: ok");
}
