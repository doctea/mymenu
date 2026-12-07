const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');
const { removeTree } = require('./host_test_util');

const include = path.resolve(__dirname, '..', 'include');
const foundling = process.env.FOUNDLING_DIR || path.resolve(__dirname, '..', '..', 'foundling', 'include');
const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'direct-control-feedback-'));

const source = `
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
#include "menu_direct_control_feedback.h"

static std::vector<MenuFlashMessage> flashed;
void message_flash(const MenuFlashMessage &message) { flashed.push_back(message); }

struct Lane : DirectControlHost {
    const char *name;
    int level = 2;
    int pan = 0;
    explicit Lane(const char *name) : name(name) {}
    size_t get_direct_control_count() const override { return 2; }
    const DirectControl *get_direct_control(size_t index) const override;
    const char *get_direct_control_host_label() override { return name; }
};

struct LevelControl : TypedDirectControl<Lane, int> {
    using TypedDirectControl::TypedDirectControl;
    int get_value(const Lane &lane) const override { return lane.level; }
    void set_value(Lane &lane, int value) const override { lane.level = value; }
    int minimum_value(const Lane &) const override { return 0; }
    int maximum_value(const Lane &) const override { return 8; }
};

struct PanControl : TypedDirectControl<Lane, int> {
    using TypedDirectControl::TypedDirectControl;
    int get_value(const Lane &lane) const override { return lane.pan; }
    void set_value(Lane &lane, int value) const override { lane.pan = value; }
    int minimum_value(const Lane &) const override { return -4; }
    int maximum_value(const Lane &) const override { return 4; }
};

const DirectControl *Lane::get_direct_control(size_t index) const {
    static const LevelControl level("level", "Level");
    static const PanControl pan("pan", "Pan");
    static const DirectControl *const controls[] = {&level, &pan};
    return index < 2 ? controls[index] : nullptr;
}

int main() {
    Lane kick("Kick"), snare("Snare");
    const DirectControl &level = *kick.get_direct_control(0);
    const DirectControl &pan = *kick.get_direct_control(1);
    DirectControlFeedback feedback("APC40");

    feedback.report_change(kick, level);
    feedback.report_change(kick, level);
    assert(flashed.empty());
    level.set(kick, 6);
    feedback.flush();
    assert(flashed.size() == 1);
    assert(std::string(flashed[0].source) == "Kick" && std::string(flashed[0].text) == "Level 6");
    assert(flashed[0].has_value_indicator && !flashed[0].value_indicator_centered);
    assert(flashed[0].value_indicator == 0.75f && !flashed[0].log_to_history);
    assert(flashed[0].update_key != 0);

    feedback.report_change(snare, level);
    feedback.flush();
    assert(flashed.size() == 2 && flashed[1].update_key != flashed[0].update_key);
    feedback.report_change(kick, level);
    feedback.flush();
    assert(flashed[2].update_key == flashed[0].update_key);

    pan.set(kick, -2);
    feedback.report_change(kick, pan);
    feedback.flush();
    assert(std::string(flashed.back().text) == "Pan -2");
    assert(flashed.back().value_indicator_centered && flashed.back().value_indicator == -0.5f);

    feedback.flush();
    assert(flashed.size() == 4);

    // a note says why a change isn't heard yet; a repeat before flush() takes the newest style
    DirectControlChangeStyle style;
    style.note = "master x0";
    feedback.report_change(kick, level, style);
    style.note = "frozen";
    style.centred = true;
    feedback.report_change(kick, level, style);
    feedback.flush();
    assert(flashed.size() == 5 && std::string(flashed.back().text) == "Level 6 (frozen)");
    // a 0..8 control asked to be centred: 6 of 8 is half way from the middle to the top
    assert(flashed.back().value_indicator_centered && flashed.back().value_indicator == 0.5f);
    assert(flashed.back().colour == feedback.colour);
    flashed.pop_back();

    // a change can bring its own colour, e.g. the pattern it edits
    DirectControlChangeStyle coloured;
    coloured.has_colour = true;
    coloured.colour = 0x1234;
    feedback.report_change(kick, level, coloured);
    feedback.flush();
    assert(flashed.size() == 5 && flashed.back().colour == 0x1234);
    flashed.pop_back();

    DirectControlSlot slots[8];
    for (int index = 0; index < 2; ++index) {
        slots[index] = {&kick, kick.get_direct_control(index)};
        slots[index + 4] = {&snare, snare.get_direct_control(index)};
    }
    slots[2] = {&kick, kick.get_direct_control(0)};
    feedback.report_mapping("Device 2", slots, 8);
    char text[64];
    feedback.format_mapping(text, sizeof(text));
    assert(std::string(text) == "Kick 1-3, Snare 5-6");
    feedback.format_mapping(text, 12);
    assert(std::string(text) == "Kick 1-3");
    feedback.format_mapping(text, 8);
    assert(std::string(text) == "");
    feedback.flush();
    assert(flashed.size() == 5);
    assert(std::string(flashed.back().source) == "APC40 Device 2");
    assert(std::string(flashed.back().text) == "Kick 1-3, Snare 5-6");
    assert(flashed.back().log_to_history && !flashed.back().has_value_indicator);
    const uint32_t mapping_key = flashed.back().update_key;

    DirectControlSlot empty[4];
    feedback.report_mapping(nullptr, empty, 4);
    feedback.flush();
    assert(std::string(flashed.back().text) == "Nothing mapped" && flashed.back().update_key == mapping_key);
    assert(std::string(flashed.back().source) == "APC40");

    DirectControlFeedback crowded("Test");
    Lane lanes[6] = {Lane("A"), Lane("B"), Lane("C"), Lane("D"), Lane("E"), Lane("F")};
    for (auto &lane : lanes)
        crowded.report_change(lane, level);
    flashed.clear();
    crowded.flush();
    assert(flashed.size() == DIRECT_CONTROL_FEEDBACK_MAX_CHANGES);
    puts("direct control feedback host tests passed");
}
`;

try {
    fs.writeFileSync(path.join(directory, 'Arduino.h'), '#pragma once\n#include <cstdint>\n#include <cstring>\n#include <cstdio>\nclass String {};\n#define constrain(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))\n');
    fs.writeFileSync(path.join(directory, 'test.cpp'), source);
    const executable = path.join(directory, 'test');
    const compile = spawnSync(process.env.CXX || 'g++', [
        '-std=c++11', '-Wall', '-Wextra', '-Wno-unused-parameter', '-DENABLE_SCREEN', '-DENABLE_MENU_FLASH=1',
        '-fsanitize=undefined', '-fno-sanitize-recover=all',
        '-I', directory, '-I', include, '-I', foundling,
        path.join(directory, 'test.cpp'), '-o', executable
    ], { encoding: 'utf8' });
    if (compile.status !== 0) {
        process.stderr.write(compile.stderr);
        process.exitCode = 1;
    } else {
        const run = spawnSync(executable, [], { encoding: 'utf8' });
        process.stdout.write(run.stdout || '');
        process.stderr.write(run.stderr || '');
        process.exitCode = run.status || (run.signal ? 1 : 0);
    }
} finally {
    removeTree(directory);
}
