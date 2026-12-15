// Boots a generated Game Boy program through the Gambatte API, as Provenance's
// bridge does, and checks video, audio, the resampler and save states.
#include <gambatte/gambatte.h>
#include <gambatte/resample/resampler.h>
#include <gambatte/resample/resamplerinfo.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

// The installed gbint.h must give every consumer the engine's own integer type,
// whatever it defines, or the runFor and saveState symbols don't link.
static_assert(sizeof(gambatte::uint_least32_t) == 4, "gambatte samples and pixels are 32-bit");

static void fail(int code, const char *what) {
    fprintf(stderr, "smoke: %s\n", what);
    exit(code);
}

// Gambatte asks the frontend for input through this callback; nothing is pressed.
static unsigned input_calls = 0;
static unsigned no_input(void *context) {
    if (context == &input_calls) ++input_calls;
    return 0;
}

static const int width = 160, height = 144;
// One video frame is 35112 stereo samples; runFor may overshoot by up to 2064.
static const std::size_t frame_samples = 35112, overshoot = 2064;
// Gambatte keeps DMG colours as 15-bit BGR and widens each 5-bit channel back
// to 8 bits, so pick channels that survive that unchanged (0 and 255). Pure red
// also shows a red/blue swap in that conversion, which magenta would hide.
static const unsigned long shade = 0xFF0000;

// A 32 KiB ROM-only cartridge. The program starts a 512 Hz square wave on
// sound channel 2, sets every background colour to shade 3, then counts at
// $C000 forever.
static std::vector<unsigned char> build_rom() {
    std::vector<unsigned char> rom(0x8000, 0);
    static const unsigned char entry[] = {0x00, 0xC3, 0x50, 0x01};  // nop : jp $0150
    memcpy(&rom[0x100], entry, sizeof entry);
    memcpy(&rom[0x134], "PVSMOKE", 7);
    rom[0x143] = 0x00;  // DMG only
    rom[0x147] = 0x00;  // ROM only
    rom[0x148] = 0x00;  // 32 KiB
    rom[0x149] = 0x00;  // no RAM
    static const unsigned char program[] = {
        0xF3,              // di
        0x3E, 0x80, 0xE0, 0x26,  // NR52: sound on
        0x3E, 0x77, 0xE0, 0x24,  // NR50: full volume
        0x3E, 0xFF, 0xE0, 0x25,  // NR51: every channel to both sides
        0x3E, 0x80, 0xE0, 0x16,  // NR21: 50% duty
        0x3E, 0xF0, 0xE0, 0x17,  // NR22: volume 15, no envelope
        0x3E, 0x00, 0xE0, 0x18,  // NR23: frequency low
        0x3E, 0x87, 0xE0, 0x19,  // NR24: trigger, frequency high (2048 - $700 -> 512 Hz)
        0x3E, 0xFF, 0xE0, 0x47,  // BGP: every colour index shows shade 3
        0x21, 0x00, 0xC0,  // ld hl, $C000
        0x34,              // loop: inc (hl)
        0x18, 0xFD,        // jr loop
    };
    memcpy(&rom[0x150], program, sizeof program);
    unsigned char sum = 0;
    for (int i = 0x134; i <= 0x14C; i++) sum = sum - rom[i] - 1;
    rom[0x14D] = sum;
    return rom;
}

struct Frame {
    std::vector<gambatte::uint_least32_t> video;
    std::vector<gambatte::uint_least32_t> audio;
    unsigned char counter;
};

static gambatte::GB gb;
static std::vector<gambatte::uint_least32_t> video(width * height);
static std::vector<gambatte::uint_least32_t> audio(frame_samples + overshoot);

// Runs until a frame is drawn, the way the bridge does, keeping the audio.
static Frame run_frame() {
    Frame frame;
    for (int calls = 0;; calls++) {
        if (calls > 4) fail(3, "runFor drew no frame");
        std::size_t samples = frame_samples;
        const std::ptrdiff_t drawn = gb.runFor(video.data(), width, audio.data(), samples);
        if (samples == 0 || samples > frame_samples + overshoot) fail(3, "runFor produced a bad sample count");
        frame.audio.insert(frame.audio.end(), audio.begin(), audio.begin() + samples);
        if (drawn >= 0) break;
    }
    frame.video = video;
    frame.counter = gb.wramData(0)[0];
    return frame;
}

// A save state is a header, a thumbnail, then records: a NUL-terminated label,
// a 24-bit big-endian payload size and the payload. Walks them from the first
// record, so bytes inside a payload are never taken for a label. Returns the
// label's offset and sets size, or returns 0 if the label is missing or a
// record runs past the end.
static size_t find_record(const std::vector<char> &bytes, size_t n, size_t first, const char *label, size_t &size) {
    for (size_t at = first; at < n;) {
        const void *nul = memchr(&bytes[at], 0, n - at);
        if (!nul) return 0;
        const size_t len_at = size_t(static_cast<const char *>(nul) - bytes.data()) + 1;
        if (n - len_at < 3) return 0;
        const size_t len = (size_t(uint8_t(bytes[len_at])) << 16) | (size_t(uint8_t(bytes[len_at + 1])) << 8) | uint8_t(bytes[len_at + 2]);
        if (len > n - len_at - 3) return 0;
        if (!strcmp(&bytes[at], label)) {
            size = len;
            return at;
        }
        at = len_at + 3 + len;
    }
    return 0;
}

static std::string temp_dir() {
    char path[] = "/tmp/gambatte-smoke-XXXXXX";
    if (!mkdtemp(path)) fail(2, "mkdtemp failed");
    return path;
}

int main() {
    const std::string dir = temp_dir();
    const std::string rom_path = dir + "/smoke.gb", state_path = dir + "/smoke.gqs";
    const std::vector<unsigned char> rom = build_rom();
    FILE *file = fopen(rom_path.c_str(), "wb");
    if (!file || fwrite(rom.data(), 1, rom.size(), file) != rom.size() || fclose(file)) fail(2, "could not write the ROM");

    gb.setInputGetter(&no_input, &input_calls);
    gb.setSaveDir(dir);
    for (int pal = 0; pal < 3; pal++)
        for (int colour = 0; colour < 4; colour++)
            gb.setDmgPaletteColor(pal, colour, colour == 3 ? shade : 0xFFFFFF);
    // As the bridge loads a DMG cartridge: no boot ROM, no CGB_MODE.
    const gambatte::LoadRes result = gb.load(rom_path, gambatte::GB::NO_BIOS);
    if (result != gambatte::LOADRES_OK) {
        fprintf(stderr, "smoke: load: %s\n", gambatte::to_string(result).c_str());
        return 2;
    }
    if (!gb.isLoaded() || gb.isCgb()) fail(2, "the ROM did not load as a DMG cartridge");
    if (gb.romTitle() != "PVSMOKE") fail(2, "wrong ROM title");
    if (!gb.romData() || gb.romSize() < rom.size() || memcmp(gb.romData(), rom.data(), rom.size()))
        fail(2, "romData does not hold the ROM");

    // Let the program set up the palette and the sound, then check them.
    for (int i = 0; i < 10; i++) run_frame();
    Frame frame = run_frame();
    for (gambatte::uint_least32_t pixel : frame.video)
        if ((pixel & 0xFFFFFF) != shade) fail(5, "the screen is not shade 3");
    gambatte::uint_least32_t low = UINT32_MAX, high = 0;
    for (gambatte::uint_least32_t sample : frame.audio) {
        const std::int16_t left = std::int16_t(sample & 0xFFFF);
        if (std::uint32_t(left + 0x8000) < low) low = left + 0x8000;
        if (std::uint32_t(left + 0x8000) > high) high = left + 0x8000;
    }
    if (high - low < 1000) fail(6, "the square wave is silent");
    if (frame.audio.size() < frame_samples - overshoot || frame.audio.size() > frame_samples + overshoot)
        fail(6, "a frame is not about 35112 samples");
    if (input_calls == 0) fail(7, "the input callback was never called");

    // The bridge's resampler: 2097152 Hz stereo down to 48 kHz.
    Resampler *resampler = ResamplerInfo::get(2).create(2097152, 48000, 2 * overshoot);
    if (!resampler) fail(6, "no resampler");
    std::vector<short> resampled(frame.audio.size() * 2);
    std::size_t out = 0;
    for (std::size_t at = 0; at < frame.audio.size(); at += overshoot) {
        const std::size_t count = std::min(overshoot, frame.audio.size() - at);
        out += resampler->resample(resampled.data() + out * 2,
                                   reinterpret_cast<const short *>(frame.audio.data() + at), count);
    }
    delete resampler;
    // 35112 samples at 2 MHz is 1/59.7 s, about 804 samples at 48 kHz, less the filter delay.
    if (out < 600 || out > 900) fail(6, "the resampler output is the wrong length");

    // Save, record, load, and check the replay matches.
    if (!gb.saveState(frame.video.data(), width, state_path)) fail(8, "saveState failed");
    std::vector<Frame> recorded;
    for (int i = 0; i < 8; i++) recorded.push_back(run_frame());
    if (recorded.front().counter == recorded.back().counter) fail(8, "the program is not running");
    {
        // A truncated state must be refused before it touches the machine.
        std::FILE *in = std::fopen(state_path.c_str(), "rb");
        std::vector<char> bytes(1 << 20);
        const size_t n = in ? std::fread(bytes.data(), 1, bytes.size(), in) : 0;
        if (in) std::fclose(in);
        const std::string cut_path = dir + "/cut.gqs";
        std::FILE *cut = std::fopen(cut_path.c_str(), "wb");
        if (!cut || n < 64) fail(8, "could not copy the state");
        std::fwrite(bytes.data(), 1, n - 7, cut);
        std::fclose(cut);
        if (gb.loadState(cut_path)) fail(8, "a truncated state loaded");
        // A state that ends after its thumbnail has no CPU records. The header
        // is 0xFF, the format version and the mode, then the thumbnail length.
        if (uint8_t(bytes[0]) != 0xFF) fail(8, "the state header changed");
        const size_t thumb = (size_t(uint8_t(bytes[3])) << 16) | (size_t(uint8_t(bytes[4])) << 8) | uint8_t(bytes[5]);
        if (6 + thumb >= n) fail(8, "the thumbnail length is wrong");
        cut = std::fopen(cut_path.c_str(), "wb");
        if (!cut) fail(8, "could not copy the state");
        std::fwrite(bytes.data(), 1, 6 + thumb, cut);
        std::fclose(cut);
        if (gb.loadState(cut_path)) fail(8, "a state without records loaded");
        unlink(cut_path.c_str());
        // A WRAM record one byte short is refused before anything is restored.
        static const char wram_label[] = "wram";
        size_t wram_len = 0;
        const size_t wram_at = find_record(bytes, n, 6 + thumb, wram_label, wram_len);
        if (!wram_at || wram_len != gb.wramSize()) fail(8, "could not find the WRAM record");
        const size_t len_at = wram_at + sizeof wram_label;
        std::vector<char> shorter(bytes.begin(), bytes.begin() + n);
        shorter.erase(shorter.begin() + (std::ptrdiff_t)(len_at + 3));
        shorter[len_at] = char((wram_len - 1) >> 16);
        shorter[len_at + 1] = char((wram_len - 1) >> 8);
        shorter[len_at + 2] = char(wram_len - 1);
        const std::vector<unsigned char> wram_before(gb.wramData(0), gb.wramData(0) + gb.wramSize());
        cut = std::fopen(cut_path.c_str(), "wb");
        if (!cut || std::fwrite(shorter.data(), 1, shorter.size(), cut) != shorter.size() || std::fclose(cut))
            fail(8, "could not write the short state");
        if (gb.loadState(cut_path)) fail(8, "a state with a short WRAM record loaded");
        if (memcmp(gb.wramData(0), wram_before.data(), wram_before.size())) fail(8, "a refused state changed WRAM");
        unlink(cut_path.c_str());
        // A PC record with no payload would load as PC 0; it is refused instead.
        size_t pc_len = 0;
        const size_t pc_at = find_record(bytes, n, 6 + thumb, "pc", pc_len);
        if (!pc_at || pc_len != 2) fail(8, "could not find the PC record");
        std::vector<char> empty_pc(bytes.begin(), bytes.begin() + n);
        empty_pc[pc_at + 5] = 0;
        empty_pc.erase(empty_pc.begin() + (std::ptrdiff_t)(pc_at + 6), empty_pc.begin() + (std::ptrdiff_t)(pc_at + 8));
        int regs_before[10], regs_after[10];
        gb.getRegs(regs_before);
        cut = std::fopen(cut_path.c_str(), "wb");
        if (!cut || std::fwrite(empty_pc.data(), 1, empty_pc.size(), cut) != empty_pc.size() || std::fclose(cut))
            fail(8, "could not write the state with an empty PC record");
        if (gb.loadState(cut_path)) fail(8, "a state with an empty PC record loaded");
        gb.getRegs(regs_after);
        if (memcmp(regs_before, regs_after, sizeof regs_before)) fail(8, "a refused state changed the CPU registers");
        unlink(cut_path.c_str());
    }
    {
        // States from the 2014 engine (header 0x00 0x01) use another format and are refused.
        const std::string old_path = dir + "/old.gqs";
        std::FILE *old = std::fopen(old_path.c_str(), "wb");
        const unsigned char header[] = {0x00, 0x01, 0x00, 0x00, 0x00, 'c', 'c', 0x00, 0x00, 0x00, 0x04, 1, 2, 3, 4};
        if (!old || std::fwrite(header, 1, sizeof header, old) != sizeof header || std::fclose(old))
            fail(8, "could not write the old state");
        if (gb.loadState(old_path)) fail(8, "a 2014-format state loaded");
        unlink(old_path.c_str());
    }
    if (!gb.loadState(state_path)) fail(8, "loadState failed");
    for (int i = 0; i < 8; i++) {
        const Frame replay = run_frame();
        if (replay.video != recorded[i].video) fail(9, "replayed video differs");
        if (replay.audio != recorded[i].audio) fail(9, "replayed audio differs");
        if (replay.counter != recorded[i].counter) fail(9, "replayed RAM differs");
    }

    unlink(rom_path.c_str());
    unlink(state_path.c_str());
    rmdir(dir.c_str());
    puts("gambatte smoke: ok");
    return 0;
}
