#pragma once

#include "engine/custom_stage_json.hpp"
#include "engine/custom_stage_sprites.hpp"
#include "engine/mainbus.hpp"
#include "engine/shuffle_rom.hpp"
#include "engine/stage_catalog.hpp"
#include <algorithm>
#include <tuple>
#include <array>
#include <cctype>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace CustomStage {

// Deterministic shuffled cycle of donor tanker stages (default: canonical
// refueling stages 3, 9, 11, 16, 19, 21) with no adjacent repeats across cycle
// boundaries. Supports pinning an explicit stage number when validated.
class VariantPicker {
public:
    explicit VariantPicker(uint32_t seed = 0x54414e4bu) : rng(seed) {}

    unsigned pick(const std::vector<unsigned>& variants, unsigned pinned = 0) {
        if (variants.empty())
            throw std::runtime_error("Variant list must not be empty");
        if (pinned) {
            if (std::find(variants.begin(), variants.end(), pinned) == variants.end())
                throw std::runtime_error("Pinned tanker variant is not a valid refueling stage");
            last = pinned;
            return pinned;
        }
        if (variants.size() == 1u) {
            last = variants.front();
            return last;
        }
        if (cursor >= bag.size() || bag.size() != variants.size()) {
            bag = variants;
            do {
                for (unsigned size = unsigned(bag.size()); size > 1u; --size) {
                    const uint32_t threshold = uint32_t(0u - size) % size;
                    uint32_t r{};
                    do { r = uint32_t(rng()); } while (r < threshold);
                    std::swap(bag[size - 1u], bag[r % size]);
                }
            } while (last != 0u && bag.front() == last);
            cursor = 0u;
        }
        last = bag[cursor++];
        return last;
    }

    static std::vector<unsigned> discover_tanker_stages(const Roms& rom) {
        const unsigned count = StageCatalog::count(rom);
        std::vector<unsigned> found;
        for (unsigned s = 1; s <= count; ++s) {
            const auto stage = StageCatalog::get(rom, s);
            uint32_t ev = stage.events;
            for (unsigned n = 0; n < 8192u && ev + 8u <= rom.maincpu.length; ++n, ev += 8u) {
                if (StageCatalog::Detail::word(rom, ev) == 0xffffu) break;
                const uint8_t cmd = rom.maincpu.rom[ev + 2u];
                if (cmd == 12u) break;
                // $DEE4 dispatches command 0 by the word at +4. Offset 4
                // reaches $DEFC, where $DF0A sets tanker flag $FFFF90FE bit 0.
                if (cmd == 0u && StageCatalog::Detail::word(rom, ev + 4u) == 4u) {
                    found.push_back(s);
                    break;
                }
            }
        }
        return found;
    }

private:
    std::mt19937 rng;
    std::vector<unsigned> bag;
    size_t cursor{};
    unsigned last{};
};

namespace Detail {

inline std::array<uint8_t, 8> encode_hud_title(std::string_view name) {
    std::array<uint8_t, 8> out;
    out.fill(0x20u); // ASCII space in the ROM tilemap font
    size_t pos = 0;
    for (unsigned char ch : name) {
        if (pos >= out.size()) break;
        if (ch >= 'a' && ch <= 'z') ch = static_cast<unsigned char>(ch - 'a' + 'A');
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '/' || ch == '-')
            out[pos++] = ch;
    }
    return out;
}

inline bool stage_has_command18(const Roms& canonical, unsigned stage_number) {
    if (stage_number <= 1u || stage_number > StageCatalog::count(canonical))
        return false;
    uint32_t event = StageCatalog::get(canonical, stage_number - 1u).events;
    for (unsigned record = 0; record < 8192u; ++record, event += 8u) {
        StageCatalog::Detail::range(canonical, event, 8u);
        if (StageCatalog::Detail::word(canonical, event) == 0xffffu) break;
        const uint8_t command = canonical.maincpu.rom[event + 2u];
        if (command == 18u) return true;
        if (command == 12u) break;
    }
    return false;
}

} // namespace Detail

// Compiles a declarative CustomStage::Definition into an isolated, owned Roms
// image in expanded upper Main-CPU ROM (0x40000..0x80000). Canonical ROM bytes
// and all 68000 instructions remain untouched.
class RomView {
public:
    explicit RomView(const Roms& canonical, const Definition& definition)
        : def(definition) {
        const unsigned count = StageCatalog::count(canonical);
        if (!def.slot || def.slot >= count)
            throw std::runtime_error("Custom stage slot must be between 1 and count - 1");
        const unsigned donor = def.donor_stage();
        if (!donor || donor > count)
            throw std::runtime_error("Custom stage donor stage out of range");
        if (def.enemy_stage && (!*def.enemy_stage || *def.enemy_stage > count))
            throw std::runtime_error("Custom stage enemy_stage out of range");
        if (def.scenery_stage && (!*def.scenery_stage || *def.scenery_stage > count))
            throw std::runtime_error("Custom stage scenery_stage out of range");
        if (canonical.maincpu.length > 0x40000u)
            throw std::runtime_error("CustomStage::RomView requires an unmodified canonical main ROM");

        Shuffle::Detail::clone(canonical.maincpu, owned.maincpu, 0x80000u);
        for (auto member : {&Roms::subcpu, &Roms::tiles, &Roms::sprites,
                            &Roms::road, &Roms::soundcpu, &Roms::pcm})
            Shuffle::Detail::clone(canonical.*member, owned.*member);

        apply_rom_patches();
        sprite_overrides.prepare(owned, def.sprites);

        const unsigned target_pos = def.slot - 1u;
        const unsigned donor_pos = donor - 1u;

        // 1. Copy donor setup/road/curve/color words into target_pos, then apply overrides.
        for (const uint32_t base : {0x32196u, 0x32324u, 0x32452u, 0x30d54u}) {
            StageCatalog::Detail::range(canonical, base, count * 2u);
            std::copy_n(canonical.maincpu.rom + base + donor_pos * 2u, 2u,
                        owned.maincpu.rom + base + target_pos * 2u);
        }
        if (def.road_setup)
            Shuffle::Detail::write16(owned, 0x32196u + target_pos * 2u, *def.road_setup);
        if (def.sky_setup)
            Shuffle::Detail::write16(owned, 0x32324u + target_pos * 2u, *def.sky_setup);
        if (def.curve_setup)
            Shuffle::Detail::write16(owned, 0x32452u + target_pos * 2u, *def.curve_setup);

        for (const uint32_t base : {0x32352u, 0x32224u}) {
            for (unsigned bank = 0; bank < 4u; ++bank) {
                const uint32_t table = base + bank * 0x40u;
                StageCatalog::Detail::range(canonical, table, count * 2u);
                std::copy_n(canonical.maincpu.rom + table + donor_pos * 2u, 2u,
                            owned.maincpu.rom + table + target_pos * 2u);
            }
        }

        // 2. Music table ($2B604): preserve inherited song continuity across all positions.
        StageCatalog::Detail::range(canonical, 0x2b604u, count);
        auto resolve_canonical_music = [&](unsigned pos) {
            while (pos && canonical.maincpu.rom[0x2b604u + pos] == 0x80u)
                --pos;
            return canonical.maincpu.rom[0x2b604u + pos];
        };
        uint8_t previous_music = 0x80u;
        for (unsigned pos = 0; pos < count; ++pos) {
            const unsigned src = (pos == target_pos) ? donor_pos : pos;
            uint8_t music = resolve_canonical_music(src);
            uint8_t command = canonical.maincpu.rom[0x2b604u + src];
            if (pos == target_pos && def.music_cmd && *def.music_cmd != 0x80u) {
                music = *def.music_cmd;
                command = *def.music_cmd;
            } else if (command == 0x80u && (!pos || music != previous_music)) {
                command = music;
            }
            owned.maincpu.rom[0x2b604u + pos] = command;
            previous_music = music;
        }

        // 3. Stage HUD title ($2B6AC, 8 bytes) and donor 32-byte inline palette row ($2EA16).
        // $2EA16 is copied by OMainPalette::animate ($13FB8) directly to palette RAM $121E22
        // (Palette $F1); it must preserve the donor stage's 32-byte palette row.
        StageCatalog::Detail::range(canonical, 0x2b6acu, count * 8u);
        StageCatalog::Detail::range(canonical, 0x2ea16u, count * 32u);
        const auto title8 = Detail::encode_hud_title(def.name);
        std::copy(title8.begin(), title8.end(), owned.maincpu.rom + 0x2b6acu + target_pos * 8u);
        std::copy_n(canonical.maincpu.rom + 0x2ea16u + donor_pos * 32u, 32u,
                    owned.maincpu.rom + 0x2ea16u + target_pos * 32u);

        // 4. Relocate all 5 indexed palette blocks into upper ROM (0x40000+) before
        // touching cold-start aliases, then apply custom ocean/atmosphere colors.
        const bool keyed = def.sky_keyed();
        uint32_t cursor = 0x40000u;
        constexpr std::array<std::pair<uint32_t, unsigned>, 5> palette_tables{{
            {0x140dau, 64u}, {0x1413au, 256u}, {0x14196u, 256u},
            {0x141f2u, 256u}, {0x1424eu, 256u}
        }};
        for (const auto& [base, bytes] : palette_tables) {
            for (unsigned pos = 0; pos < count; ++pos) {
                const unsigned src = (pos == target_pos) ? donor_pos : pos;
                const uint32_t source_addr = StageCatalog::Detail::pointer(canonical, base + src * 4u);
                const uint32_t relocated = append(canonical, source_addr, bytes, cursor);
                if (pos == target_pos && base == 0x140dau && keyed) {
                    key_sky_gradient(canonical, donor, relocated);
                } else if (pos == target_pos && base == 0x140dau && def.custom_ocean) {
                    // Populate both the initial (+2) and target (+34) 14-word horizon/sea
                    // gradients in the 64-byte 0x140da block used by OMainPalette::blend.
                    for (unsigned w = 0; w < 14u; ++w) {
                        const RGBColor c = (w < 7u)
                            ? def.ocean.sky_at(double(w) / 6.0)
                            : def.ocean.sea_at(double(w - 7u) / 6.0);
                        const uint16_t color = c.rgb555();
                        Shuffle::Detail::write16(owned, relocated + 2u + w * 2u, color);
                        Shuffle::Detail::write16(owned, relocated + 34u + w * 2u, color);
                    }
                }
                if (pos == target_pos)
                    for (const auto& patch : def.palette_patches)
                        if (patch.table == base)
                            Shuffle::Detail::write16(owned, relocated + patch.word * 2u, patch.color.rgb555());
                Shuffle::Detail::write32(owned, base + pos * 4u, relocated);
            }
        }

        // Update cold-start palette aliases from position 0's relocated blocks.
        copy_owned(0x2bc60u, StageCatalog::Detail::pointer(owned, 0x140dau) + 34u, 28u);
        copy_owned(0x2cff4u, StageCatalog::Detail::pointer(owned, 0x1413au), 256u);
        copy_owned(0x2dbf4u, StageCatalog::Detail::pointer(owned, 0x14196u), 256u);
        copy_owned(0x2bf60u, StageCatalog::Detail::pointer(owned, 0x141f2u) + 7u * 32u + 2u, 28u);

        // 5. Compile stage descriptors and 8-byte event programs into upper ROM.
        alternate.assign(count, false);
        for (unsigned pos = 0; pos < count; ++pos) {
            const unsigned src_stage = (pos == target_pos) ? donor : (pos + 1u);
            const auto source = StageCatalog::get(canonical, src_stage);
            alternate[pos] = Detail::stage_has_command18(canonical, src_stage);

            const uint32_t descriptor = append(canonical, source.descriptor, 20u, cursor);
            if (pos == target_pos && (def.custom_ocean || keyed)) {
                // Clone the 8-byte primary sky-ground block at descriptor+0 and the
                // 24-byte alternate sky-ground block at descriptor+4 ($13D10 / $13DF0)
                // and install custom X-Board RGB555 colors.
                const uint16_t sky555 = keyed ? sky_key_color().rgb555() : def.ocean.sky.rgb555();
                const uint16_t haze555 = keyed ? sky555 : def.ocean.haze.rgb555();
                const uint16_t sea555 = def.ocean.water.rgb555();
                const uint16_t band555 = def.ocean.water_band.value_or(def.ocean.water).rgb555();
                const uint32_t primary_pal = StageCatalog::Detail::pointer(canonical, source.descriptor);
                if (primary_pal + 8u <= canonical.maincpu.length) {
                    sky_fill = def.custom_ocean ? def.ocean.sky.rgb555() : StageCatalog::Detail::word(canonical, primary_pal);
                    const uint32_t custom_pal = append(canonical, primary_pal, 8u, cursor);
                    Shuffle::Detail::write16(owned, custom_pal, sky555);
                    Shuffle::Detail::write16(owned, custom_pal + 2u, sky555);
                    if (def.custom_ocean) {
                        Shuffle::Detail::write16(owned, custom_pal + 4u, sea555);
                        Shuffle::Detail::write16(owned, custom_pal + 6u, band555);
                    }
                    Shuffle::Detail::write32(owned, descriptor, custom_pal);
                }
                const uint32_t alt_pal = StageCatalog::Detail::pointer(canonical, source.descriptor + 4u);
                if (alt_pal + 24u <= canonical.maincpu.length) {
                    const uint32_t custom_alt = append(canonical, alt_pal, 24u, cursor);
                    Shuffle::Detail::write16(owned, custom_alt + 0u, haze555);
                    Shuffle::Detail::write16(owned, custom_alt + 2u, haze555);
                    // In the ROM these two words hold the stage's ground color, so a
                    // keyed sky has to leave them alone or the ground would key too.
                    if (keyed && def.custom_ocean) {
                        Shuffle::Detail::write16(owned, custom_alt + 4u, sea555);
                        Shuffle::Detail::write16(owned, custom_alt + 6u, band555);
                    } else if (!keyed) {
                        Shuffle::Detail::write16(owned, custom_alt + 4u, sky555);
                        Shuffle::Detail::write16(owned, custom_alt + 6u, sky555);
                    }
                    if (def.custom_ocean) {
                        for (unsigned w = 0; w < 8u; ++w) {
                            const uint16_t stripe = def.ocean.sea_at(double(w) / 7.0).rgb555();
                            Shuffle::Detail::write16(owned, custom_alt + 8u + w * 2u, stripe);
                        }
                    }
                    Shuffle::Detail::write32(owned, descriptor + 4u, custom_alt);
                }
            }

            // Palette patches on the descriptor's own sky/ground blocks: primary
            // (+0: sky, sky, ground, ground) and alternate (+4: sky x2, ground x2,
            // then the eight road/runway colors).
            if (pos == target_pos) {
                for (const auto& [tag, offset, bytes] : {std::tuple{PalettePatch::primary, 0u, 8u},
                                                         std::tuple{PalettePatch::alternate, 4u, 24u}}) {
                    if (std::none_of(def.palette_patches.begin(), def.palette_patches.end(),
                                     [&](const PalettePatch& p) { return p.table == tag; }))
                        continue;
                    uint32_t block = StageCatalog::Detail::pointer(owned, descriptor + offset);
                    if (block < 0x40000u) {
                        block = append(canonical, block, bytes, cursor);
                        Shuffle::Detail::write32(owned, descriptor + offset, block);
                    }
                    for (const auto& patch : def.palette_patches)
                        if (patch.table == tag)
                            Shuffle::Detail::write16(owned, block + patch.word * 2u, patch.color.rgb555());
                }
            }

            if (pos == target_pos) {
                if (def.scenery_stage) {
                    const auto sc_donor = StageCatalog::get(canonical, *def.scenery_stage);
                    const uint32_t sc_ptr = StageCatalog::Detail::pointer(canonical, sc_donor.descriptor + 12u);
                    Shuffle::Detail::write32(owned, descriptor + 12u, sc_ptr);
                }
                const unsigned enemy_donor_stage = def.enemy_stage ? *def.enemy_stage : donor;
                const auto en_donor = StageCatalog::get(canonical, enemy_donor_stage);
                const uint32_t donor_enemies = StageCatalog::Detail::pointer(canonical, en_donor.descriptor + 8u);
                if (!def.custom_enemy_waves.empty() || def.replace_enemy_waves || !def.scenery_patterns.empty()) {
                    const auto patterns = emit_scenery_patterns(canonical, cursor);
                    const uint32_t enemies_addr = cursor;
                    compile_target_enemy_waves(canonical, donor_enemies, cursor, patterns);
                    Shuffle::Detail::write32(owned, descriptor + 8u, enemies_addr);
                } else if (def.enemy_stage) {
                    Shuffle::Detail::write32(owned, descriptor + 8u, donor_enemies);
                }
            }

            const uint32_t events_addr = cursor;
            if (pos == target_pos) {
                compile_target_events(canonical, source.events, cursor);
            } else {
                copy_filtered_events(canonical, source.events, cursor);
            }

            // Use the slot's own canonical selector so all 23 selectors remain unique
            // even when a custom stage borrows its content from another donor slot!
            const uint8_t slot_selector = StageCatalog::get(canonical, pos + 1u).selector;
            owned.maincpu.rom[0x32482u + pos] = slot_selector;
            Shuffle::Detail::write32(owned, 0x3249au + uint32_t(slot_selector) * 4u, descriptor);
            Shuffle::Detail::write32(owned, descriptor + 16u, events_addr);
        }
    }

    RomView(const RomView&) = delete;
    RomView& operator=(const RomView&) = delete;
    RomView(RomView&&) = delete;
    RomView& operator=(RomView&&) = delete;

    Roms& rom() { return owned; }
    const Roms& rom() const { return owned; }
    const Definition& definition() const { return def; }

    bool needs_alternate_palette(unsigned position) const {
        if (position >= alternate.size())
            throw std::out_of_range("CustomStage position out of range");
        return alternate[position];
    }

    uint32_t compiled_events_address() const {
        return StageCatalog::get(owned, def.slot).events;
    }

    uint32_t compiled_enemy_waves_address() const {
        const auto stage = StageCatalog::get(owned, def.slot);
        return StageCatalog::Detail::pointer(owned, stage.descriptor + 8u);
    }

    // Reserved sky color. Dark and otherwise unused by the game's art, so that a
    // pixel of exactly this value can only be sky, and so that a palette blend
    // leaving the stage dims the sky for a moment rather than flashing it.
    static constexpr RGBColor sky_key_color() { return {24, 16, 32}; }
    // What a keyed sky with no backdrop image shows behind its layers: the stage's
    // ocean color if it sets one, otherwise the donor stage's own sky color.
    uint16_t sky_fill_word() const { return sky_fill; }

    SpriteOverrides sprite_overrides;

private:
    uint16_t sky_fill{};
    Definition def;
    Roms owned;
    std::vector<bool> alternate;

    // The 14 gradient words run from sky down into the ground, and how many of each
    // varies by stage (13+1 on stage 1, 10+4 on stage 8's target gradient). OMainPalette
    // blends the two lists position by position, so a position is ground when either
    // list holds a ground color there; keying only one end would fade key into ground.
    void key_sky_gradient(const Roms& canonical, unsigned donor, uint32_t relocated) {
        const auto source = StageCatalog::get(canonical, donor);
        const uint32_t primary = StageCatalog::Detail::pointer(canonical, source.descriptor);
        const uint32_t alt = StageCatalog::Detail::pointer(canonical, source.descriptor + 4u);
        std::vector<uint16_t> ground;
        if (primary + 8u <= canonical.maincpu.length) {
            ground.push_back(StageCatalog::Detail::word(canonical, primary + 4u));
            ground.push_back(StageCatalog::Detail::word(canonical, primary + 6u));
        }
        if (alt + 8u <= canonical.maincpu.length) {
            ground.push_back(StageCatalog::Detail::word(canonical, alt + 4u));
            ground.push_back(StageCatalog::Detail::word(canonical, alt + 6u));
        }
        const uint16_t key = sky_key_color().rgb555();
        const uint16_t water = def.ocean.water.rgb555();
        const auto is_ground = [&](uint32_t address) {
            return std::find(ground.begin(), ground.end(), StageCatalog::Detail::word(owned, address)) != ground.end();
        };
        for (unsigned w = 0; w < 14u; ++w) {
            const uint32_t initial = relocated + 2u + w * 2u, target = relocated + 34u + w * 2u;
            const bool ground_position = is_ground(initial) || is_ground(target);
            if (!ground_position) {
                Shuffle::Detail::write16(owned, initial, key);
                Shuffle::Detail::write16(owned, target, key);
            } else if (def.custom_ocean) {
                Shuffle::Detail::write16(owned, initial, water);
                Shuffle::Detail::write16(owned, target, water);
            }
        }
    }

    void apply_rom_patches() {
        for (const auto& patch : def.rom_patches) {
            if (!patch.data) throw std::runtime_error("ROM patch has no data: " + patch.asset);
            auto& region = patch.region == RomPatch::Region::tiles ? owned.tiles :
                           patch.region == RomPatch::Region::sprites ? owned.sprites :
                           patch.region == RomPatch::Region::road ? owned.road : owned.pcm;
            if (uint64_t(patch.offset) + patch.data->size() > region.length)
                throw std::runtime_error("ROM patch extends past its region: " + patch.asset);
            std::copy(patch.data->begin(), patch.data->end(), region.rom + patch.offset);
        }
    }

    void copy_owned(uint32_t destination, uint32_t source, unsigned bytes) {
        StageCatalog::Detail::range(owned, source, bytes);
        StageCatalog::Detail::range(owned, destination, bytes);
        std::copy_n(owned.maincpu.rom + source, bytes, owned.maincpu.rom + destination);
    }

    uint32_t append(const Roms& source_rom, uint32_t address, unsigned bytes, uint32_t& cursor) {
        StageCatalog::Detail::range(source_rom, address, bytes);
        StageCatalog::Detail::range(owned, cursor, bytes);
        const uint32_t result = cursor;
        std::copy_n(source_rom.maincpu.rom + address, bytes, owned.maincpu.rom + cursor);
        cursor += bytes;
        return result;
    }

    void emit_record(const EventRecord& rec, uint32_t& cursor) {
        StageCatalog::Detail::range(owned, cursor, 8u);
        const auto bytes = rec.encode();
        std::copy(bytes.begin(), bytes.end(), owned.maincpu.rom + cursor);
        cursor += 8u;
    }

    void copy_filtered_events(const Roms& canonical, uint32_t event, uint32_t& cursor) {
        bool terminal = false;
        for (unsigned record = 0; record < 8192u; ++record, event += 8u) {
            StageCatalog::Detail::range(canonical, event, 8u);
            if (StageCatalog::Detail::word(canonical, event) == 0xffffu) break;
            const uint8_t command = canonical.maincpu.rom[event + 2u];
            if (command != 18u)
                append(canonical, event, 8u, cursor);
            if (command == 12u) {
                if (StageCatalog::Detail::word(canonical, event + 8u) != 0xffffu)
                    throw std::runtime_error("Stage terminal event lacks its sentinel");
                append(canonical, event + 8u, 8u, cursor);
                terminal = true;
                break;
            }
        }
        if (!terminal)
            throw std::runtime_error("Canonical stage has no terminal event");
    }

    void compile_target_events(const Roms& canonical, uint32_t donor_events, uint32_t& cursor) {
        std::vector<EventRecord> stream;
        EventRecord terminal_record{0x0100u, 12u, {0, 0, 0, 0, 0}};
        EventRecord sentinel_record{0xffffu, 0u, {0, 0, 0, 0, 0}};
        bool found_donor_terminal = false;

        for (unsigned record = 0; record < 8192u; ++record, donor_events += 8u) {
            StageCatalog::Detail::range(canonical, donor_events, 8u);
            const uint16_t word0 = StageCatalog::Detail::word(canonical, donor_events);
            if (word0 == 0xffffu) break;
            EventRecord rec;
            rec.tick = word0;
            rec.command = canonical.maincpu.rom[donor_events + 2u];
            for (unsigned i = 0; i < 5u; ++i)
                rec.params[i] = canonical.maincpu.rom[donor_events + 3u + i];
            if (rec.command == 12u) {
                if (StageCatalog::Detail::word(canonical, donor_events + 8u) != 0xffffu)
                    throw std::runtime_error("Donor terminal event lacks its sentinel");
                terminal_record = rec;
                for (unsigned i = 0; i < 5u; ++i)
                    sentinel_record.params[i] = canonical.maincpu.rom[donor_events + 11u + i];
                sentinel_record.command = canonical.maincpu.rom[donor_events + 10u];
                found_donor_terminal = true;
                break;
            }
            if (!def.replace_events && rec.command != 18u) {
                rec.validate_control();
                stream.push_back(rec);
            }
        }
        if (!found_donor_terminal)
            throw std::runtime_error("Donor stage has no terminal event");

        bool explicit_terminal = false;
        for (const auto& custom : def.custom_events) {
            custom.validate_control();
            if (custom.command == 12u) {
                terminal_record = custom;
                explicit_terminal = true;
            } else {
                stream.push_back(custom);
            }
        }

        std::stable_sort(stream.begin(), stream.end(), [](const EventRecord& a, const EventRecord& b) {
            return a.tick < b.tick;
        });

        if (!explicit_terminal && !stream.empty() && stream.back().tick >= terminal_record.tick) {
            const uint32_t next_tick = std::min<uint32_t>(0xfffeu, uint32_t(stream.back().tick) + 16u);
            terminal_record.tick = static_cast<uint16_t>(next_tick);
        }

        for (const auto& rec : stream)
            emit_record(rec, cursor);
        emit_record(terminal_record, cursor);
        emit_record(sentinel_record, cursor);
    }

    // Places each grid in upper ROM and returns the stream records that select them.
    std::vector<EventRecord> emit_scenery_patterns(const Roms& canonical, uint32_t& cursor) {
        std::vector<EventRecord> records;
        for (const auto& pattern : def.scenery_patterns) {
            for (unsigned entry = 1; entry < 16u; ++entry) {
                const uint8_t object = pattern.data[128u + entry];
                if (!object) continue;
                const uint32_t table = 0x3f000u + uint32_t(object) * 8u;
                StageCatalog::Detail::range(canonical, table, 8u);
                StageCatalog::Detail::range(canonical, StageCatalog::Detail::pointer(canonical, table), 4u);
            }
            StageCatalog::Detail::range(owned, cursor, uint32_t(pattern.data.size()));
            const uint32_t address = cursor;
            std::copy(pattern.data.begin(), pattern.data.end(), owned.maincpu.rom + cursor);
            cursor += uint32_t(pattern.data.size());
            EventRecord record;
            record.tick = pattern.tick;
            record.command = pattern.command;
            record.params = {0u, uint8_t(address >> 24), uint8_t(address >> 16), uint8_t(address >> 8), uint8_t(address)};
            records.push_back(record);
        }
        return records;
    }

    void compile_target_enemy_waves(const Roms& canonical, uint32_t donor_waves, uint32_t& cursor,
                                    const std::vector<EventRecord>& patterns) {
        std::vector<EventRecord> stream;
        if (!def.replace_enemy_waves && donor_waves + 8u <= canonical.maincpu.length) {
            for (unsigned record = 0; record < 8192u && donor_waves + 8u <= canonical.maincpu.length; ++record, donor_waves += 8u) {
                const uint16_t word0 = StageCatalog::Detail::word(canonical, donor_waves);
                if (word0 == 0xffffu) break;
                EventRecord rec;
                rec.tick = word0;
                rec.command = canonical.maincpu.rom[donor_waves + 2u];
                for (unsigned i = 0; i < 5u; ++i)
                    rec.params[i] = canonical.maincpu.rom[donor_waves + 3u + i];
                stream.push_back(rec);
            }
        }
        for (const auto& custom : def.custom_enemy_waves) {
            custom.validate_enemy_wave();
            const uint32_t form_entry = 0x3f000u + uint32_t(custom.params[0]) * 8u;
            StageCatalog::Detail::range(canonical, form_entry, 8u);
            const uint32_t wave_ptr = StageCatalog::Detail::pointer(canonical, form_entry);
            StageCatalog::Detail::range(canonical, wave_ptr, 4u);
            stream.push_back(custom);
        }
        stream.insert(stream.end(), patterns.begin(), patterns.end());
        std::stable_sort(stream.begin(), stream.end(), [](const EventRecord& a, const EventRecord& b) {
            return a.tick < b.tick;
        });
        for (const auto& rec : stream)
            emit_record(rec, cursor);
        emit_record(EventRecord{0xffffu, 0u, {0, 0, 0, 0, 0}}, cursor);
    }
};

// Installs settled custom sky, sea, and 14-word horizon gradient colors into
// the primary road palette bank ($122F00, $122E40..$122E5E, $122E00..$122E0E,
// $121D02..$121D1C) at $138FE / $13CE8 when a custom stage uses custom_ocean
// on a non-alternate stage donor.
inline void prepare_primary_ocean_palette(MainBus& bus, const Roms& active, unsigned position) {
    const auto stage = StageCatalog::get(active, position + 1);
    const auto primary = StageCatalog::Detail::pointer(active, stage.descriptor);
    const auto gradient = StageCatalog::Detail::pointer(active, 0x140da + position * 4);
    StageCatalog::Detail::range(active, primary, 8);
    StageCatalog::Detail::range(active, gradient, 62);
    const uint32_t sky = StageCatalog::Detail::pointer(active, primary);
    const uint32_t ground = StageCatalog::Detail::pointer(active, primary + 4);
    bus.write16(0x122f00, uint16_t(sky >> 16));
    for (unsigned i = 0; i < 8; ++i)
        bus.write32(0x122e40 + i * 4, sky);
    for (unsigned i = 0; i < 4; ++i)
        bus.write32(0x122e00 + i * 4, ground);
    for (unsigned word = 0; word < 14; ++word)
        bus.write16(0x121d02 + word * 2,
                    StageCatalog::Detail::word(active, gradient + 34 + word * 2));
}

} // namespace CustomStage

