#pragma once

#include "hwvideo/player_aircraft.hpp"
#include <cstdlib>
#include <utility>

namespace Presentation {

// Main $34DE8 contains five pitch rows of 25 bank selectors. Repeated
// pointers share an authored pose. Sub $9E4 selects the actual distance frame.
class EnemyAircraftAssets {
    struct Frame {
        unsigned address, root, width, height, bank, offset, pitch;
    };
    std::vector<Frame> frames;
public:
    EnemyAircraftAssets(std::span<const uint8_t> main, std::span<const uint8_t> sub) {
        const auto word = [](auto rom, unsigned address) {
            return unsigned(rom[address]) << 8 | rom[address + 1];
        };
        constexpr unsigned family_table = 0x34de8;
        if (main.size() < family_table + 20 || sub.size() < 0xbe0) return;
        const auto pointer = [&](unsigned address) {
            return ((word(main, address) << 16) | word(main, address + 2)) & 0xffffff;
        };
        std::vector<unsigned> roots;
        for (unsigned pitch = 0; pitch < 5; ++pitch) {
            const unsigned row = pointer(family_table + pitch * 4);
            if (!row || row + 25 * 4 > main.size()) return;
            for (unsigned bank = 0; bank < 25; ++bank) {
                const auto root = pointer(row + bank * 4);
                if (std::find(roots.begin(), roots.end(), root) == roots.end()) roots.push_back(root);
            }
        }
        if (roots.size() != 35 || std::find(roots.begin(), roots.end(), 0x11530) == roots.end()) return;
        std::vector<int> offsets{0};
        for (unsigned z = 1; z < 64; ++z) {
            const int offset = int16_t(word(sub, 0x9e4 + z * 8 + 4));
            if (std::find(offsets.begin(), offsets.end(), offset) == offsets.end()) offsets.push_back(offset);
        }
        std::vector<Frame> catalog;
        for (const auto root : roots) for (const auto offset : offsets) {
            const unsigned address = root + offset;
            if (address < 0x10000 || address + 16 > sub.size() || address % 16) return;
            const Frame frame{address, root, word(sub, address), word(sub, address + 2) + 1,
                word(sub, address + 4) >> 9, word(sub, address + 6), word(sub, address + 8)};
            if (!frame.pitch || frame.pitch > 63 || frame.width != frame.pitch * 8 || frame.height > 4096 ||
                (word(sub, address + 4) & ~0xe00u) ||
                frame.offset + frame.pitch * frame.height > 65536 ||
                word(sub, address + 10) != frame.pitch * (frame.height - 1) ||
                word(sub, address + 12) || word(sub, address + 14)) return;
            catalog.push_back(frame);
        }
        std::sort(catalog.begin(), catalog.end(), [](const Frame& a, const Frame& b) {
            return std::tie(a.bank, a.pitch, a.offset) < std::tie(b.bank, b.pitch, b.offset);
        });
        frames = std::move(catalog);
    }

    bool contains(unsigned root, unsigned address, unsigned width = 0, unsigned height = 0) const {
        return std::any_of(frames.begin(), frames.end(), [&](const Frame& frame) {
            return frame.root == root && frame.address == address &&
                (!width || frame.width == width) && (!height || frame.height == height);
        });
    }

    std::optional<PlayerAircraftDraw> match(const std::array<uint16_t,8>& d, unsigned top,
            unsigned bottom, int anchor, std::span<const unsigned> roots) const {
        if ((d[0] & 0xd000) || (d[3] & 0xc800) || (d[4] & 0x0800)) return {};
        const int pitch = int16_t((d[2] >> 1) | ((d[4] & 0x1000) << 3)) >> 8;
        if (!pitch) return {};
        const unsigned bank = (d[0] >> 9) & 7, stride = unsigned(std::abs(pitch));
        const bool backwards = !(d[4] & 0x4000), reverse_rows = pitch < 0;
        // Undo the ROM's choice of first word before looking up the frame.
        const unsigned offset = uint16_t(d[1] - (backwards ? stride - 1 : 0));
        const auto first = std::lower_bound(frames.begin(), frames.end(), std::pair{bank, stride},
            [](const Frame& frame, const auto& key) {
                return std::pair{frame.bank, frame.pitch} < key;
            });
        const Frame* match = nullptr;
        for (auto it = first; it != frames.end() && it->bank == bank && it->pitch == stride; ++it) {
            const auto start = it->offset + (reverse_rows ? it->pitch * (it->height - 1) : 0);
            if (start != offset) continue;
            if (match) return {};
            match = &*it;
        }
        if (!match || std::find(roots.begin(), roots.end(), match->root) == roots.end()) return {};

        const unsigned hz = std::max(64u, unsigned(d[4] & 2047));
        const unsigned vz = std::max(64u, unsigned(d[3] & 2047));
        const unsigned width = (match->width * 512 + hz - 1) / hz;
        const unsigned height = (match->height * 512 + vz - 1) / vz;
        const unsigned rows = std::min(height, (d[5] & 4095u) + 1);
        const bool leftwards = !(d[4] & 0x2000), upwards = !(d[4] & 0x8000);
        int x = d[2] & 511;
        if (x < 128 && leftwards) x += 512;
        x = anchor == INT32_MIN ? x - 190 : anchor;
        const int y = int(d[0] & 511) - 256;
        const int clip_top = std::max(int(top), upwards ? y - int(rows) + 1 : y);
        const int clip_bottom = std::min(int(bottom), upwards ? y : y + int(rows) - 1);
        if (clip_top > clip_bottom) return {};
        return PlayerAircraftDraw{match->address, match->width, match->height,
            leftwards ? x - int(width) + 1 : x, upwards ? y - int(height) + 1 : y,
            width, height, unsigned(clip_top), unsigned(clip_bottom),
            backwards != leftwards, reverse_rows != upwards, 0, match->root};
    }
};
}
