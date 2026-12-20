#pragma once

#include "hwvideo/player_aircraft.hpp"
#include "hwvideo/projectile_art.hpp"
#include "hwvideo/sprite_scene.hpp"
#include <cstdlib>
#include <tuple>
#include <utility>

namespace Presentation {

// A ROM frame can be shared by objects in different palettes, such as
// parked scenery trucks and landing-sequence service vehicles.
struct SpriteArtSelection {
    unsigned root{};
    std::optional<unsigned> palette;
    std::optional<std::array<float,2>> attachment{};
    bool player_damage{};
    unsigned plume_phase{};
    bool operator==(const SpriteArtSelection&) const = default;
    // Main $EA86 changes the falling hull's palette before breakup.
    // The same color on a shadow or an explosion is unrelated.
    static bool impact_palette(bool damage,unsigned registered,unsigned live) {
        return damage && registered==0xf2 && live==0x2c;
    }
    bool matches(unsigned frame,unsigned color,bool damage=false) const {
        return player_damage==damage && root==frame && (!palette || *palette==color ||
            impact_palette(damage,*palette,color));
    }
};

// Enemy orientation selectors supply the authored roots. Repeated pointers
// share a pose; Sub $9E4 selects the actual distance frame.
class EnemyAircraftAssets {
    static constexpr unsigned carrier_root=0x19c70;
    struct Frame {
        unsigned address, root, width, height, bank, offset, pitch, projectile, palette;
        SpriteOwner required_owner{};
        bool blank{};
        OverlayPalette overlay_palette{};
        bool scenery{};
    };
    std::vector<Frame> frames;
    ProjectileArt projectile_art;
public:
    EnemyAircraftAssets(std::span<const uint8_t> main, std::span<const uint8_t> sub): projectile_art(main) {
        const auto word = [](auto rom, unsigned address) {
            return unsigned(rom[address]) << 8 | rom[address + 1];
        };
        if (sub.size() < 0xbe0) return;
        const auto pointer = [&](unsigned address) {
            if (address + 4 > main.size()) return 0u;
            return ((word(main, address) << 16) | word(main, address + 2)) & 0xffffff;
        };
        const auto read_row = [&](std::vector<unsigned>& roots, unsigned row, unsigned count) {
            if (!row || row + count * 4 > main.size()) return false;
            for (unsigned bank = 0; bank < count; ++bank) {
                const auto root = pointer(row + bank * 4);
                if (std::find(roots.begin(), roots.end(), root) == roots.end()) roots.push_back(root);
            }
            return true;
        };
        std::vector<int> offsets{0};
        for (unsigned z = 1; z < 64; ++z) {
            const int offset = int16_t(word(sub, 0x9e4 + z * 8 + 4));
            if (std::find(offsets.begin(), offsets.end(), offset) == offsets.end()) offsets.push_back(offset);
        }
        const auto register_family = [&](std::span<const unsigned> roots, unsigned expected_root, size_t count, unsigned projectile=0, unsigned palette=0, bool lods=true,
                SpriteOwner required_owner=SpriteOwner::unknown, bool blank=false) {
            if (roots.size() != count || std::find(roots.begin(), roots.end(), expected_root) == roots.end()) return;
            std::vector<Frame> catalog;
            for (const auto root : roots) for (const auto offset : offsets) {
                if (!lods && offset) continue;
                const unsigned address = root + offset;
                if (address < 0x10000 || address + 16 > sub.size() || address % 16) return;
                const Frame frame{address, root, word(sub, address), word(sub, address + 2) + 1,
                    word(sub, address + 4) >> 9, word(sub, address + 6), word(sub, address + 8), projectile, palette,
                    required_owner, blank};
                if (!frame.pitch || frame.pitch > 63 || frame.width != frame.pitch * 8 || frame.height > 4096 ||
                    (word(sub, address + 4) & ~0xe00u) ||
                    frame.offset + frame.pitch * frame.height > 65536 ||
                    word(sub, address + 10) != frame.pitch * (frame.height - 1) ||
                    word(sub, address + 12) || word(sub, address + 14)) return;
                catalog.push_back(frame);
            }
            frames.insert(frames.end(), catalog.begin(), catalog.end());
        };

        // Main $34DE8 selects a row of 25 bank entries per pitch.
        std::vector<unsigned> roots;
        bool valid = true;
        for (unsigned pitch = 0; pitch < 5; ++pitch)
            valid = read_row(roots, pointer(0x34de8 + pitch * 4), 25) && valid;
        if (valid) register_family(roots, 0x11530, 35);

        // Main $2EE2/$2F3E use $37E2 to select enemy art. Its Stage 1
        // head-on entry points to $4116: six words precede 38 bank entries.
        roots.clear();
        const unsigned head_on = pointer(0x37e2 + 4 * 4);
        if (head_on && read_row(roots, head_on + 12, 38))
            register_family(roots, 0x1e7e0, 7);

        // Main $7622/$7798 select the alternate bank rows through $2757E.
        // These rows include the steep poses omitted by some $37E2 selectors.
        struct BankRows { unsigned root, first, count, poses; };
        constexpr BankRows remaining[]{
            {0x18af0, 0, 4, 16}, {0x19a40, 4, 3, 21},
            {0x19cc0, 7, 3, 21}, {0x1e5b0, 11, 1, 7},
        };
        for (const auto& family : remaining) {
            roots.clear();
            valid = true;
            for (unsigned i = 0; i < family.count; ++i)
                valid = read_row(roots, pointer(0x2757e + (family.first + i) * 4), 24) && valid;
            if (valid) register_family(roots, family.root, family.poses);
        }

        // Main $7ED8-$7F36 selects a signed elevation offset through
        // $35088, then one of the row's 16 bank entries.
        constexpr unsigned helicopter_table = 0x35088;
        if (main.size() >= helicopter_table + 8) {
            roots.clear();
            valid = true;
            for (unsigned i = 0; i < 4; ++i) {
                const auto row = helicopter_table + int16_t(word(main, helicopter_table + i * 2));
                valid = read_row(roots, row, 16) && valid;
            }
            if (valid) register_family(roots, 0x18000, 20);
        }

        // Main $8466 reads each scenery entry's graphics table. Its hit
        // and award bytes (+6/+7) select the scoring ground targets ($8C1C,
        // $E542). Read their art roots from the ROM just like the air rows.
        const auto ground_begin=frames.size();
        constexpr unsigned ground_table = 0x3f000;
        if (main.size() >= ground_table + 256 * 8) {
            roots.clear();
            valid = true;
            for (unsigned object = 0; object < 256; ++object) {
                const unsigned entry = ground_table + object * 8;
                const auto hit = main[entry + 6], award = main[entry + 7];
                if (!hit || !award || hit == 0xff || award == 0xff) continue;
                const unsigned art = pointer(entry);
                if (!art || art + 4 > main.size() || !main[art] ||
                    !read_row(roots, art + 4, main[art])) {
                    valid = false;
                    break;
                }
            }
            if (valid) register_family(roots, 0x19310, 11);
        }

        // The scenery pack covers selected foliage and architecture entries.
        // Resolve their bank rows through the same object directory as $8466.
        struct SceneryRow { unsigned object, neutral, count; };
        constexpr SceneryRow scenery[]{
            {0x54, 0x11080, 3}, // Scrub patch
            {0x76, 0x12640, 5}, // Cypress grove
            {0x16, 0x12af0, 5}, // Autumn canopy bank
            {0x6b, 0x140f0, 5}, // Palm grove
            {0x8d, 0x15180, 3}, // Sparse tropical trees
            {0x42, 0x15310, 5}, // Bare trees
            {0x89, 0x16320, 5}, // Deciduous tree row
            {0x0e, 0x165f0, 3}, // Bright green canopy
            {0x1a, 0x166e0, 3}, // Golden canopy
            {0x3d, 0x1d0e0, 5}, // Dense tropical canopy
            {0xea, 0x1daa0, 1}, // Golden roadside tree
            {0xa9, 0x11170, 5}, // Stone pillar group
            {0xb6, 0x11300, 5}, // Low desert hamlet
            {0x2f, 0x12000, 3}, // Ruined colonnade
            {0x37, 0x12320, 5}, // Three-tower palace
            {0x95, 0x127d0, 5}, // Apartment blocks
            {0x96, 0x12960, 5}, // Gatehouse castle
            {0x99, 0x12c80, 5}, // Domed research complex
            {0x2a, 0x14280, 5}, // Spired church
            {0x2b, 0x14500, 5}, // Terracotta roof town
            {0x2d, 0x14820, 5}, // Thatched village
            {0x38, 0x14cd0, 5}, // Blue roof village
            {0x26, 0x14e60, 5}, // Fortification wall
            {0x97, 0x14ff0, 5}, // Round stone tower
            {0x2e, 0x154a0, 5}, // Green roof settlement
            {0x55, 0x15630, 5}, // Twin capped towers
            {0x71, 0x157c0, 5}, // Stepped pyramid
            {0x9c, 0x16190, 5}, // Twin-crane works
            {0x2c, 0x1c500, 5}, // Stone column
            {0x02, 0x14000, 3}, // Jagged sandstone outcrop
            {0x9f, 0x14410, 3}, // Scattered boulder field
            {0x34, 0x167d0, 5}, // Dark shale shelves
            {0x08, 0x16af0, 3}, // Rounded shore boulders
            {0x39, 0x1d270, 1}, // Canyon cliff slab
            {0x9a, 0x124b0, 5}, // Rock-rimmed pool
            {0x28, 0x12e10, 3}, // Sparse gravel field
            {0x56, 0x16960, 5}, // Lily pad cluster
            {0xc9, 0x1d960, 1}, // Timber palisade
            {0xe6, 0x1da00, 1}, // Low stone wall
            {0x65, 0x15bd0, 5}, // Small terrain glint
            {0x01, 0x15f60, 7}, // Sea surface patch
            {0xe9, 0x16500, 3}, // Cumulus bank
            {0x31, 0x1da50, 1}, // Scattered surface specks
        };
        for (const auto& group : scenery) {
            const unsigned row=pointer(ground_table+group.object*8);
            if (!row || row+4>main.size() || main[row]!=group.count) continue;
            roots.clear();
            if (read_row(roots,row+4,group.count))
                register_family(roots,group.neutral,group.count);
        }
        // Both scored and decorative scenery use the same oversized projection.
        for(size_t i=ground_begin;i<frames.size();++i)frames[i].scenery=true;

        // Carrier departure and landing both request this hull. Sub $9E4
        // selects its four smaller records from the common zoom table.
        const unsigned carrier = pointer(0x108be);
        if (carrier == pointer(0x11bd2))
            register_family({&carrier,1}, carrier_root, 1, 0, 0x6f);

        // The refuel projection requests the body, the same wing twice
        // (one flipped), and a boom selected by an eight-byte timing row.
        // These records are separate cels, with no alternate zoom records.
        const unsigned fuselage = pointer(0x1689e), wing = pointer(0x168d4);
        register_family({&fuselage,1}, 0x1d770, 1, 0, 0x46, false);
        if (wing == pointer(0x16912))
            register_family({&wing,1}, 0x1d780, 1, 0, 0x70, false);
        roots.clear();
        for (unsigned row = 0; row < 19; ++row) {
            const unsigned root = pointer(0x166ce + row * 8 + 2);
            if (std::find(roots.begin(), roots.end(), root) == roots.end()) roots.push_back(root);
        }
        register_family(roots, 0x1d790, 10, 0, 0x8c, false);

        // $12A1A is the four-step walking cycle, with one repeated cel.
        roots.clear();
        if (read_row(roots,0x12a1a,4))
            register_family(roots,0x1ed30,3);
        // The ROM's extra standing-crew art has no known live object selector.
        const unsigned crew_group=pointer(0x3fcac);
        register_family({&crew_group,1},0x1ee20,1);
        // $13090 selects one of two three-entry turn rows and their palettes.
        // The two service trucks already share records with scenery IDs F3/F5.
        for (const auto table : {0x130c0u,0x130d8u}) {
            roots.clear();
            for (unsigned i=0;i<3;++i) roots.push_back(pointer(table+i*8));
            const bool motorcycle=table==0x130c0;
            register_family(roots,motorcycle?0x1f180:0x1f270,3,0,motorcycle?0xc1:0x65);
        }

        // Exhaust selectors point at interleaved cels. A physical frame can
        // serve multiple phase/bank/LOD entries and owns a single texture.
        roots.clear();
        visit_exhaust_roots(pointer,[&](unsigned root){
            for(int offset:offsets){
                const unsigned frame=root+offset;
                if(std::find(roots.begin(),roots.end(),frame)==roots.end())roots.push_back(frame);
            }
        });
        for(unsigned frame:roots)register_family({&frame,1},frame,1,0,0x80,false);

        // Both Vulcan handlers select the same five distance records.
        const unsigned vulcan=pointer(0xa036);
        if(vulcan==0x15950 && vulcan==pointer(0x4a3a))for(int offset:offsets){
            const unsigned frame=vulcan+offset;
            // These two farthest records contain only transparent pens.
            register_family({&frame,1},frame,1,0,0,false,SpriteOwner::unknown,
                frame==0x15980 || frame==0x15990);
        }

        // Main $9D34 uses the fixed aiming indicator. $430C uses a
        // 32-cell scale row in the alternate handler.
        roots.clear();
        roots.push_back(pointer(0x9d36));
        if(read_row(roots,0x271d8,32))
            register_family(roots,0x10a00,18,0,0,false,SpriteOwner::radar_marker);

        // $7BB6 selects both lock marker rows. Some frames are also drawn
        // with palette $F1 by the player shadow, so require the lock owner.
        roots.clear();
        if(read_row(roots,0x2753e,8) && read_row(roots,0x2755e,8))
            register_family(roots,0x11ea0,9,0,0xf1,false,SpriteOwner::target_lock);

        // $F528 and $F5C0 choose the intact player damage cels. The
        // latter table is also read by enemy handlers, so require ownership.
        roots.clear();
        valid=true;
        constexpr unsigned damage_columns[]{11,11,11,11,6};
        for(unsigned pitch=0;pitch<5;++pitch){
            valid=read_row(roots,pointer(0x2b9ae + pitch*4),damage_columns[pitch]) && valid;
            valid=read_row(roots,pointer(0x34be0+pitch*4),25) && valid;
        }
        const auto register_distance_cels=[&](unsigned expected_root,size_t count,unsigned palette,
                SpriteOwner owner=SpriteOwner::player_damage,OverlayPalette overlay=OverlayPalette::none,bool lods=true){
            const size_t start=frames.size();
            register_family(roots,expected_root,count,0,palette,lods,owner);
            // Each distance record has its own authored image and registration.
            for(size_t i=start;i<frames.size();++i){
                frames[i].root=frames[i].address;
                frames[i].overlay_palette=overlay;
            }
        };
        if(valid)register_distance_cels(0x10000,50,0xf2);

        // The first trajectory in each $E89E variant contains the player
        // fuselage and impact effects. Only palette $15 marks fuselage cels.
        roots.clear();
        for(unsigned variant=0;variant<2;++variant){
            const unsigned trajectory=pointer(pointer(0xe89e + variant*4));
            for(unsigned entry=trajectory;trajectory && entry+8<=main.size();){
                const auto marker=word(main,entry);
                if(marker==0xffff)break;
                if(marker==0xeeee){entry+=2;continue;}
                if(main[entry+4]==0x15)read_row(roots,entry,1);
                entry+=8;
            }
        }
        register_distance_cels(0x1c820,3,0x15);

        // Only the sparse spark cels on the four $F766 companion tracks
        // get an additive metal fragment. The fire sprites remain in place.
        roots.clear();
        for(unsigned variant=0;variant<2;++variant){
            const unsigned table=pointer(0xe89e + variant*4);
            if(!table)continue;
            for(unsigned track=1;track<=4;++track){
                unsigned entry=pointer(table+track*4);
                for(unsigned i=0;entry && entry+16<=main.size() && i<256;++i){
                    const auto marker=word(main,entry);
                    if(marker==0xffff)break;
                    if(marker==0xeeee){entry+=2;continue;}
                    const auto frame=pointer(entry);
                    if(main[entry+4]==0xa2 &&
                        (frame==0x18960 || frame==0x189b0 || frame==0x19090 || frame==0x190e0))
                        read_row(roots,entry,1);
                    entry+=16;
                }
            }
        }
        register_distance_cels(0x19090,4,0xa2,SpriteOwner::player_debris);

        // $13260 supplies Mission Complete; $13418 reads eight Game Over
        // slots through $13666. Both E slots share the same distance cels.
        roots={pointer(0x13262)};
        register_distance_cels(0x1cf50,1,0xf4,SpriteOwner::unknown,OverlayPalette::mission);
        roots.clear();
        if(read_row(roots,0x13666,8))
            register_distance_cels(0x1ea10,7,0xf4,SpriteOwner::unknown,OverlayPalette::game_over);

        // The title table includes the sphere twice and eleven letter slots.
        roots.clear();
        if(read_row(roots,0x28810,13))
            register_distance_cels(0x1d720,12,0,SpriteOwner::unknown,OverlayPalette::attract);
        // These ROM records have their own cels. Require the exact published
        // frame at draw time, including for records without an observed producer.
        roots={0x1ec40,0x1ec90,0x1ece0,0x1e540};
        register_distance_cels(0x1ec40,4,0,SpriteOwner::unknown,OverlayPalette::attract);
        roots={pointer(0x9d20)};
        register_distance_cels(0x1e5a0,1,0xf1,SpriteOwner::unknown,OverlayPalette::attract,false);
        roots={pointer(0xaf20)};
        register_distance_cels(0x1ef10,1,0xda,SpriteOwner::unknown,OverlayPalette::attract,false);
        roots={0x1ef20};
        register_distance_cels(0x1ef20,1,0,SpriteOwner::unknown,OverlayPalette::attract,false);

        unsigned projectile=0;
        for (const auto& pose:projectile_art.entries())
            register_family({&pose.root,1},pose.root,1,++projectile);

        std::sort(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) {
            return std::tie(a.bank, a.pitch, a.offset) < std::tie(b.bank, b.pitch, b.offset);
        });
    }

    bool contains(unsigned root, unsigned address, unsigned width = 0, unsigned height = 0,
            bool player_damage=false, std::optional<unsigned> palette={}) const {
        return std::any_of(frames.begin(), frames.end(), [&](const Frame& frame) {
            return player_crash_art(frame.required_owner)==player_damage &&
                (!player_damage || palette==frame.palette) && frame.root == root && frame.address == address &&
                (!width || frame.width == width) && (!height || frame.height == height);
        });
    }

    bool blank(unsigned root) const {
        return std::any_of(frames.begin(),frames.end(),[&](const auto& frame){
            return frame.root==root && frame.address==root && frame.blank;
        });
    }

    std::optional<PlayerAircraftDraw> match(const std::array<uint16_t,8>& d, unsigned top,
            unsigned bottom, int anchor, std::span<const SpriteArtSelection> selections,
            SpriteOwner owner=SpriteOwner::unknown,unsigned selected_frame=0,SpriteShift shift={},
            bool debris_overlay=false,int uncropped_left=INT32_MIN,int uncropped_bottom=INT32_MIN) const {
        if ((d[0] & 0xd000) || (d[3] & 0xc800) || (d[4] & 0x0800)) return {};
        const int pitch = int16_t((d[2] >> 1) | ((d[4] & 0x1000) << 3)) >> 8;
        if (!pitch) return {};
        const unsigned bank = (d[0] >> 9) & 7, stride = unsigned(std::abs(pitch));
        const bool backwards = !(d[4] & 0x4000), reverse_rows = pitch < 0;
        // Undo the ROM's choice of first word before looking up the frame.
        const unsigned offset = uint16_t(d[1] - (backwards ? stride - 1 : 0));
        const unsigned hz = std::max(64u, unsigned(d[4] & 2047));
        const unsigned vz = std::max(64u, unsigned(d[3] & 2047));
        const bool leftwards = !(d[4] & 0x2000), upwards = !(d[4] & 0x8000);
        int x = d[2] & 511;
        if (x < 128 && leftwards) x += 512;
        x = (anchor == INT32_MIN ? x - 190 : anchor)+shift.x;
        const int y = int(d[0] & 511) - 256+shift.y;
        const auto registered_crop = [&](const Frame& frame) {
            return frame.address==selected_frame &&
                (frame.root==carrier_root || player_crash_art(owner) ||
                 (frame.scenery && owner==SpriteOwner::object));
        };
        const bool clipped_left=!leftwards && uncropped_left!=INT32_MIN && uncropped_left<x;
        const bool clipped_bottom=upwards && uncropped_bottom!=INT32_MIN && uncropped_bottom>y;
        const auto first = std::lower_bound(frames.begin(), frames.end(), std::pair{bank, stride},
            [](const Frame& frame, const auto& key) {
                return std::pair{frame.bank, frame.pitch} < key;
            });
        const Frame* match = nullptr;
        const Frame* player_damage = nullptr;
        const Frame* attract_overlay = nullptr;
        const unsigned palette=d[6]&255;
        const auto has_art=[&](const Frame& frame){
            return std::any_of(selections.begin(),selections.end(),[&](const auto& art){
                return art.matches(frame.root,palette,player_crash_art(frame.required_owner));
            });
        };
        bool ambiguous = false;
        for (auto it = first; it != frames.end() && it->bank == bank && it->pitch == stride; ++it) {
            const auto start = it->offset + (reverse_rows ? it->pitch * (it->height - 1) : 0);
            if ((it->palette && it->palette != palette &&
                 !SpriteArtSelection::impact_palette(it->required_owner==SpriteOwner::player_damage,it->palette,palette)) ||
                (it->required_owner!=SpriteOwner::unknown && it->required_owner!=owner) ||
                (it->required_owner==SpriteOwner::radar_marker && it->address!=selected_frame) ||
                (selected_frame && (it->projectile || it->palette || it->blank) && it->address != selected_frame)) continue;
            if (start != offset) {
                if (!registered_crop(*it) || (!clipped_left && !clipped_bottom)) continue;
                // Sub $8A2/$942 skip source words and rows on oversized draws.
                // Check the adjusted source against the exact published frame
                // and its projection before clipping.
                const unsigned words=clipped_left?((x-uncropped_left)/8*hz+511)/512:0;
                const unsigned rows=clipped_bottom?((uncropped_bottom-y)*vz+511)/512:0;
                const unsigned row_start=start-rows*stride;
                if (it->scenery && clipped_left) {
                    // The scaler rounds the skipped source words down again
                    // when moving the screen anchor. At reduced scale several
                    // source words can project to the same eight-pixel step.
                    const unsigned skipped=uint16_t(backwards?row_start-offset:offset-row_start);
                    if(skipped>=stride || (skipped*512/hz)*8!=unsigned(x-uncropped_left))continue;
                } else if (offset!=uint16_t(row_start+words) && offset!=uint16_t(row_start-words)) continue;
            }
            if(player_crash_art(it->required_owner)){
                if((it->required_owner==SpriteOwner::player_debris)!=debris_overlay)continue;
                if(it->address==selected_frame && has_art(*it))player_damage=&*it;
            }else if(it->overlay_palette==OverlayPalette::attract){
                if(it->address==selected_frame && has_art(*it))attract_overlay=&*it;
            }else{
                ambiguous |= match!=nullptr;
                match = &*it;
            }
        }
        if(player_damage)match=player_damage;
        else if(attract_overlay && !debris_overlay)match=attract_overlay;
        else if (debris_overlay || ambiguous || !match || !projectile_art.permits(match->projectile,palette,
                player_crash_art(owner)?SpriteOwner::object:owner) ||
            std::none_of(selections.begin(),selections.end(),[&](const auto& art){
                return art.matches(match->root,palette);
            })) return {};

        const unsigned width = (match->width * 512 + hz - 1) / hz;
        const unsigned height = (match->height * 512 + vz - 1) / vz;
        const unsigned rows = std::min(height, (d[5] & 4095u) + 1);
        const int clip_top = std::max(int(top), upwards ? y - int(rows) + 1 : y);
        const int clip_bottom = std::min(int(bottom), upwards ? y : y + int(rows) - 1);
        if (clip_top > clip_bottom) return {};
        const int art_x=registered_crop(*match) && clipped_left?uncropped_left:x;
        const int art_bottom=registered_crop(*match) && clipped_bottom?uncropped_bottom:y;
        return PlayerAircraftDraw{match->address, match->width, match->height,
            leftwards ? x - int(width) + 1 : art_x, upwards ? art_bottom - int(height) + 1 : y,
            width, height, unsigned(clip_top), unsigned(clip_bottom),
            backwards != leftwards, reverse_rows != upwards, 0, match->root, 0, 0, 255,
            uint8_t(palette), 0xffffff, player_damage!=nullptr,SIZE_MAX,match->overlay_palette,
            match->required_owner==SpriteOwner::radar_marker};
    }
};
}
