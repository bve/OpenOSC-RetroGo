#include "retrogo/controls.hpp"
#include "retrogo/module.hpp"
#include "openosc/update/crc32.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>

using namespace retrogo;

int main(int argc, char **argv) {
    // Test the actual packaged defaults through the host's validation and
    // input code. Each transition spans the keypad debounce interval.
    assert(argc == 2);
    FILE *file = std::fopen(argv[1], "rb");
    assert(file && !std::fseek(file, 0, SEEK_END));
    const auto size = std::ftell(file);
    std::rewind(file);
    RgCoreHeader header{};
    assert(std::fread(&header, sizeof header, 1, file) == 1);
    assert(validate(header, size) == ModuleStatus::Ok && supports(header, "wad"));
    assert(header.entry[RG_SAVE] && header.entry[RG_LOAD]);
    assert(header.max_rom_size == 4196020 && !supports(header, "dmc"));
    std::vector<uint8_t> image(header.bss_offset);
    assert(std::fread(image.data(), image.size(), 1, file) == 1);
    assert(openosc::Crc32::compute(image.data(), image.size()) == header.image_crc);
    std::fclose(file);

    Bindings bindings;
    std::copy_n(header.defaults, bindings.size(), bindings.begin());
    const Bindings defaults = bindings;
    assert(defaults[RG_A] == RG_MENU_KEY);
    assert(defaults[RG_Y] == RG_F3_KEY);
    assert(validBindings(bindings, header.action_mask));
    assign(bindings, RG_Y, RG_UNBOUND);
    assert(validBindings(bindings, header.action_mask));
    assert(!translate(bindings, 1u << RG_F3_KEY));
    assign(bindings, RG_Y, RG_F3_KEY);
    assert(bindings == defaults);
    constexpr unsigned menu = 1u << RG_MENU_KEY, up = 1u << RG_UP_KEY;
    constexpr unsigned fire = 1u << RG_A, forward = 1u << RG_UP;
    Input input;
    auto edge = [&](unsigned keys, uint32_t now) {
        input.poll(keys, now);
        input.poll(keys, now + 6);
    };
    auto buttons = [&]() { return input.takeGameButtons(bindings); };

    edge(menu, 10);
    assert(input.pressed() == menu);
    input.resumeGame();
    edge(0, 30);
    assert(!buttons()); // MENU launched the game.
    edge(1u << RG_F3_KEY, 40);
    assert(buttons() == (1u << RG_Y));
    edge(0, 60);
    assert(!buttons());

    edge(menu, 100);
    assert(!buttons());
    edge(0, 150);
    input.poll(0, 165);
    assert(buttons() == fire && !buttons()); // Latched across polls for one frame.

    edge(menu, 200);
    assert(!input.pauseRequested(705) && input.pauseRequested(706));
    assert(!buttons());
    edge(0, 720);
    assert(!buttons());
    edge(menu, 800);
    input.resumeGame();
    assert(!input.pauseRequested(1310));
    edge(0, 1350);
    assert(!buttons());

    edge(menu | up, 1400);
    assert(buttons() == forward);
    edge(up, 1440);
    assert(buttons() == (fire | forward) && buttons() == forward);
    edge(0, 1500);
    assign(bindings, RG_A, RG_UNBOUND);
    assert(validBindings(bindings, header.action_mask));
    edge(menu, 1520);
    edge(0, 1540);
    assert(!buttons());
    assign(bindings, RG_A, RG_MENU_KEY);
    assert(bindings == defaults);
    assign(bindings, RG_B, RG_MENU_KEY);
    assert(bindings[RG_B] == RG_MENU_KEY && bindings[RG_A] == defaults[RG_B]);
    assign(bindings, RG_A, RG_UNBOUND);
    assign(bindings, RG_A, RG_MENU_KEY);
    assert(bindings[RG_A] == RG_MENU_KEY && bindings[RG_B] == RG_UNBOUND);
    bindings = defaults;
    assign(bindings, RG_A, RG_F3_KEY);
    assert(validBindings(bindings, header.action_mask));
    assert(bindings[RG_Y] == RG_MENU_KEY);
    edge(menu, 1600);
    assert(!buttons());
    edge(0, 1640);
    assert(buttons() == (1u << RG_Y) && !buttons());
    edge(1u << RG_F3_KEY, 1680);
    assert(buttons() == fire && buttons() == fire);
    std::puts("Packaged defaults, F3 automap, MENU tap, hold, resume and remapping passed");
}
