#!/usr/bin/env python3
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "core" / "src"
UI = ROOT / "ui" / "src"


def section(path, start, end):
    source = path.read_text(encoding="utf-8")
    first = source.index(start)
    return source[first:source.index(end, first)]


def compile_run(work, name, code, compiler, flags, sources=(), args=()):
    extension = "cpp" if compiler == "c++" else "c"
    source = work / f"{name}.{extension}"
    source.write_text(code, encoding="utf-8")
    binary = work / name
    subprocess.run([compiler, *flags, "-Wall", "-Wextra", "-Werror", str(source),
                    *map(str, sources), "-o", str(binary)], check=True)
    subprocess.run([str(binary), *args], cwd=work, check=True)


def test_ui_slots(work):
    ui = UI / "toolbox_ui.cpp"
    code = '#include "screens.hpp"\n#include <cassert>\nnamespace ghostcontrol {\n'
    code += section(ui, "std::vector<std::string_view> json_array_elements", "/* %04x")
    code += section(ui, "/* The top-level elements", "/* A boolean field")
    code += section(ui, "std::string_view slot_object(", "/* One line for a slot row")
    code += r'''
}
int main() {
    using namespace ghostcontrol;
    const auto full = R"({"slots":[{"slot":0,"device_path":"app-pad-0","connected":true},
        {"slot":1,"device_path":"vpad-0","connected":true},
        {"slot":2,"device_path":"vpad-1","connected":false},
        {"slot":3,"device_path":"vpad-2","connected":false},
        {"slot":4,"device_path":"vpad-3","connected":true}]})";
    assert(count_connected_slots(full) == 2);
    assert(json_value(virtual_slot_object(full, 0), "device_path") == "vpad-0");
    assert(json_value(virtual_slot_object(full, 3), "device_path") == "vpad-3");
    assert(json_value(slot_object(full, 0), "device_path") == "app-pad-0");
    const auto sparse = R"({"slots":[{"slot":0,"device_path":"app-pad-0","connected":true},
        {"slot":1,"device_path":"vpad-0","connected":true}]})";
    assert(count_connected_slots(sparse) == 1);
    assert(virtual_slot_object(sparse, 1).empty());
    const auto legacy = R"({"slots":[{"slot":0,"device_path":"/dev/ugen2.2","connected":true}]})";
    assert(count_connected_slots(legacy) == 1);
    assert(json_value(virtual_slot_object(legacy, 0), "device_path") == "/dev/ugen2.2");
}
'''
    compile_run(work, "virtual_slots", code, "c++", ["-std=c++20", "-I", str(UI)])


def test_ui_feedback(work):
    code = r'''
#include "screens.hpp"
#include <cassert>
namespace hui::audio {
struct CueEvent {};
enum class SoundSet { glass };
}

static void frame(int cue_count) {
    struct Feedback { std::vector<hui::audio::CueEvent> cues; } feedback;
    feedback.cues.resize(cue_count);
    int mixer = 0;
    struct Sounds {
        int played = 0;
        void play(int, hui::audio::SoundSet, const hui::audio::CueEvent &) { ++played; }
    } sounds;
    struct Music { int ducks = 0; void duck() { ++ducks; } } music;
'''
    code += section(UI / "main.cpp", "for (const hui::audio::CueEvent &event : feedback.cues)", "// NativePadBridge")
    code += r'''
    assert(sounds.played == cue_count && music.ducks == cue_count);
}

int main() {
    frame(0);
    frame(3);
    const auto section = ghostcontrol::build_screen_lightfx();
    bool test = false, stop = false;
    for (const auto &row : section.rows) {
        if (row.overlay_command && std::string_view(row.overlay_command) == "DUALSENSE_RUMBLE") {
            test = true;
            assert(row.overlay_min == 1 && row.overlay_max == 255);
        }
        if (row.command && std::string_view(row.command) == "DUALSENSE_RUMBLE_STOP") stop = true;
    }
    assert(test && stop);
}
'''
    compile_run(work, "ui_feedback", code, "c++", ["-std=c++20", "-I", str(UI)],
                [UI / "screens" / "lightfx.cpp"])


def test_preference_saves(work):
    flags = ["-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
             "-ffunction-sections", "-fdata-sections", "-I", str(CORE)]
    objects = []
    for part in ("audio/gc_audio_settings", "gc_file_safety"):
        target = work / f"{Path(part).name}.o"
        subprocess.run(["cc", *flags, "-c", str(CORE / (part + ".c")), "-o", str(target)], check=True)
        objects.append(target)
    code = r'''
#include "app_service_preferences.hpp"
#include "beta_disclaimer.hpp"
extern "C" {
#include "audio/gc_audio_settings.h"
}
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

namespace fs = std::filesystem;
const char address[] = "01:23:45:67:89:AB";

static std::string read(const fs::path &path) {
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), {}};
}

template<class Save>
static void exercise(const fs::path &target, const Save &save) {
    const auto temporary = fs::path(target.string() + ".tmp");
    const auto canary = fs::path(target.string() + ".canary");
    std::ofstream(temporary) << "interrupted write";
    assert(save());
    assert(fs::is_regular_file(target) && !fs::exists(temporary));
    const auto saved_text = read(target);
    std::ofstream(canary) << "do not change";

    fs::create_symlink(canary, temporary);
    assert(!save() && fs::is_symlink(temporary));
    assert(read(canary) == "do not change" && read(target) == saved_text);
    fs::remove(temporary);

    fs::create_hard_link(canary, temporary);
    assert(!save() && fs::hard_link_count(canary) == 2);
    assert(read(canary) == "do not change" && read(target) == saved_text);
    fs::remove(temporary);

    assert(mkfifo(temporary.c_str(), 0600) == 0);
    assert(!save() && fs::is_fifo(fs::symlink_status(temporary)));
    assert(read(target) == saved_text);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const fs::path root = argv[1];
    const auto autostart = root / "autostart.ini";
    exercise(autostart, [&] {
        ghostcontrol::AppServicePreferences preference(autostart.string());
        const auto result = preference.set_autostart(true);
        assert(!result.saved || result.verified);
        return result.saved;
    });
    const auto disclaimer = root / "disclaimer.ini";
    exercise(disclaimer, [&] {
        ghostcontrol::BetaDisclaimerPreference preference(disclaimer.string());
        const auto result = preference.set_dismissed(true);
        assert(!result.saved || result.verified);
        return result.saved;
    });
    char audio[4096];
    assert(gc_audio_settings_path(root.c_str(), address, audio, sizeof(audio)) == 0);
    uint64_t generation = 0;
    const auto settings = gc_audio_settings_defaults();
    exercise(audio, [&] {
        auto result = gc_audio_settings_save(root.c_str(), address, &settings, generation);
        if (result.saved) { assert(result.verified); generation = result.generation; }
        return result.saved != 0;
    });
}
'''
    sources = [UI / "app_service_preferences.cpp", UI / "beta_disclaimer.cpp", *objects]
    compile_run(work, "preference_saves", code, "c++", ["-std=c++20", "-Wl,--gc-sections", "-I", str(UI), "-I", str(CORE)],
                sources, [str(work)])


def test_bt_protocols(work):
    code = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef struct { int unused; } host_t;
typedef struct { uint16_t handle; uint8_t addr[6]; } link_t;
enum { CID_LE_SIG = 5, OP_LE_CONN_UPDATE = 0x2013 };
static uint8_t reply[32];
static int reply_size, conn_updates;
static unsigned le16(const uint8_t *v) { return v[0] | ((unsigned)v[1] << 8); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void l2_send(host_t *h, link_t *l, unsigned cid, const uint8_t *p, int n) {
    (void)h; (void)l; assert(cid == CID_LE_SIG && n <= (int)sizeof(reply));
    memcpy(reply, p, (size_t)n); reply_size = n;
}
static void send_cmd(host_t *h, unsigned op, const uint8_t *p, int n) {
    (void)h; (void)p; assert(op == OP_LE_CONN_UPDATE && n == 14); ++conn_updates;
}
static const char *addr_str(const uint8_t *addr) { (void)addr; return "peer"; }
static void log_line(const char *format, ...) { (void)format; }
'''
    code += section(CORE / "bt" / "host.c", "static int eir_device_id(", "/* The pad's name")
    code += section(CORE / "bt" / "le.c", "#define LE_SIG_COMMAND_REJECT", "void le_on_frame(")
    code += r'''
static void response(uint8_t code, int length, uint8_t expected, int expected_len) {
    host_t host = {0}; link_t link = {0};
    uint8_t frame[32] = {code, 3};
    put16(frame + 2, (uint16_t)(length - 4));
    reply_size = 0;
    on_le_signaling(&host, &link, frame, length);
    assert(reply_size == expected_len);
    if (reply_size) {
        assert(reply[0] == expected && reply[1] == 3);
        assert(le16(reply + 2) == (unsigned)(reply_size - 4));
    }
}

int main(void) {
    const uint8_t eir[] = {9, 0x10, 2, 0, 0x4c, 5, 0xe6, 0x0c, 1, 0};
    const uint8_t short_record[] = {8, 0x10, 2, 0x4c, 5, 0xe6, 0x0c, 1, 0};
    unsigned vid = 0, pid = 0;
    assert(eir_device_id(eir, sizeof(eir), &vid, &pid) && vid == 0x054c && pid == 0x0ce6);
    assert(!eir_device_id(eir, sizeof(eir) - 1, &vid, &pid));
    assert(!eir_device_id(short_record, sizeof(short_record), &vid, &pid));

    response(0x12, 12, 0x13, 6);
    assert(conn_updates == 1);
    response(0x14, 14, 0x15, 14);
    assert(le16(reply + 12) == 2);
    response(0x16, 8, 0, 0);
    response(0x17, 14, 0x18, 14);
    response(0x17, 22, 0x18, 22);
    assert(le16(reply + 10) == 2 && le16(reply + 20) == 0);
    response(0x17, 15, 0x01, 6);
    response(0x17, 24, 0x01, 6);
    response(0x18, 14, 0, 0);
    response(0x19, 10, 0x1a, 6);
    assert(le16(reply + 4) == 3);
    response(0x19, 8, 0x01, 6);
    response(0x06, 8, 0x01, 6);

    host_t host = {0}; link_t link = {0};
    const uint8_t truncated[] = {0x19, 3, 6, 0, 0, 0, 0, 0};
    reply_size = 0;
    on_le_signaling(&host, &link, truncated, sizeof(truncated));
    assert(reply_size == 0);
}
'''
    compile_run(work, "bt_signaling", code, "cc", ["-std=c11"])
    boot = r'''
#include "profiles.h"
#include <assert.h>
void log_line(const char *format, ...) { (void)format; }

int main(void) {
    _Alignas(max_align_t) unsigned char context[PROFILE_CTX_MAX] = {0};
    const uint8_t invalid_descriptor[] = {0xff};
    const uint8_t report[] = {1, 3, 17, 46, 193, 232};
    const uint8_t wrong_id[] = {2, 3, 17, 46, 193, 232};
    pad_state state = {0};
    assert(generic_setup(context, invalid_descriptor, sizeof(invalid_descriptor), 0, 0, NULL));
    assert(generic_profile.parse(context, report, sizeof(report), &state) == PARSE_OK);
    assert(state.buttons == (PAD_SQUARE | PAD_CROSS));
    assert(state.lx == 17 && state.ly == 46 && state.rx == 193 && state.ry == 232);
    assert(generic_profile.parse(context, report, sizeof(report) - 1, &state) == PARSE_NONE);
    assert(generic_profile.parse(context, wrong_id, sizeof(wrong_id), &state) == PARSE_NONE);
    assert(state.buttons == (PAD_SQUARE | PAD_CROSS) && state.rx == 193 && state.ry == 232);
}
'''
    compile_run(work, "bt_boot", boot, "cc", ["-std=c11", "-D_DEFAULT_SOURCE", "-I", str(CORE / "bt")],
                [CORE / "bt" / "generic.c"])


with tempfile.TemporaryDirectory(prefix="gc-pr39-40-41-") as name:
    directory = Path(name)
    test_ui_slots(directory)
    test_ui_feedback(directory)
    test_preference_saves(directory)
    test_bt_protocols(directory)
print("PASS: virtual slots, UI feedback, interrupted saves, EIR, two Bluetooth sticks and LE signaling")
