#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace Presentation {

// Selected at the request producer, before the Sub CPU discards the owner.
enum class SpriteOwner : uint8_t { unknown, object, missile_trail, missile_shadow, target_lock, player_damage, player_debris, player_shadow, radar_marker, player_refuel, player_recovery, player_carrier };

struct SpriteIdentity {
    SpriteOwner owner{};
    unsigned frame{};
    int uncropped_left=INT32_MIN, uncropped_bottom=INT32_MIN;
    uint64_t motion_key{}; // Passive producer identity, independent of depth sort.
};

inline bool player_crash_art(SpriteOwner owner) {
    return owner==SpriteOwner::player_damage || owner==SpriteOwner::player_debris;
}

class ProjectileArt {
public:
    struct Pose {
        unsigned root{};
        std::bitset<256> palettes;
        bool shared_shadow{}, trail{};
    };
private:
    std::vector<Pose> poses;

public:
    ProjectileArt(std::span<const uint8_t> main) {
        const auto word = [&](unsigned a) {
            return a + 2 <= main.size() ? unsigned(main[a]) << 8 | main[a+1] : 0u;
        };
        const auto pointer = [&](unsigned a) { return ((word(a) << 16) | word(a+2)) & 0xffffff; };
        const auto add = [&](unsigned root, unsigned color) {
            if (!root) return;
            auto found = std::find_if(poses.begin(),poses.end(),[&](const Pose& p){return p.root==root;});
            if(found==poses.end()){
                poses.push_back({});
                found=poses.end()-1;
                found->root=root;
                // Main $15016/$1509A use these same frames as missile shadows.
                found->shared_shadow=root==pointer(0x15018) || root==pointer(0x1509c);
                found->trail=root==pointer(0x28c64);
            }
            found->palettes.set(color);
        };
        if(main.size()<0x347e6)return;

        // $A364-$A376 and $A500/$A69A: the seven updates repeat the final
        // launch cel, then guided and free flight use the same body.
        for(unsigned i=1;i<=7;++i)add(pointer(0x28c24+8*i),main[0x28c28+8*i]);
        add(pointer(0xa502),main[0x28c5c+4]);
        // $555C/$5562 also emit the flight body with a different palette
        // (visible at large scale along the edge of Stage 18).
        add(pointer(0x5564),main[0x555f]);
        for(unsigned color=0xe9;color<=0xfc;++color)
            if(color<=0xf0 || color>=0xf5)add(pointer(0x28c64),color);

        // $151B8-$151FE: altitude selects the row and roll selects the cel.
        for(unsigned i=0;i<4;++i){
            const unsigned row=0x152d8+int16_t(word(0x152d8+2*i));
            for(unsigned j=0;j<16;++j)add(pointer(row+4*j),main[0x153eb]);
        }
        // $15E16/$15F14: falling debris and its ground-impact sequence.
        for(unsigned i=0;i<2;++i)for(unsigned j=0;j<3;++j)for(unsigned palette=0;palette<2;++palette)
            add(pointer(0x1618c+16*i+4*j),main[0x16188+16*i+palette]);
        for(unsigned i=0;i<10;++i)for(unsigned j=0;j<3;++j)for(unsigned palette=0;palette<2;++palette)
            add(pointer(0x160ec+16*i+4*j),main[0x160e8+16*i+palette]);
        // $8D78/$902E: shared impact plumes with three roll orientations.
        for(unsigned i=0;i<8;++i){
            const unsigned table=pointer(0x345c8+4*i);
            const unsigned count=word(table)+1;
            if(!table || count>256 || table+2+16*count>main.size())continue;
            for(unsigned j=0;j<count;++j){
                const unsigned entry=table+2+16*j;
                for(unsigned roll=0;roll<3;++roll)add(pointer(entry+4*roll),main[entry+12]);
            }
        }

        // $90AC/$9306: world and gate explosions. $F7B2: crash streams.
        for(unsigned i=0;i<10;++i){
            const unsigned table=pointer(0x347be + 4*i);
            const unsigned count=word(table)+1;
            if(!table || count>256 || table+2+8*count>main.size())continue;
            for(unsigned j=0;j<count;++j)add(pointer(table+2+8*j),main[table+6+8*j]);
        }
        for(unsigned variant=0;variant<2;++variant){
            const unsigned table=pointer(0xe89e + 4*variant);
            if(!table || table+20>main.size())continue;
            for(unsigned stream=0;stream<5;++stream){
                unsigned entry=pointer(table+4*stream);
                for(unsigned n=0;entry && entry+16<=main.size() && n<256;++n){
                    const unsigned marker=word(entry);
                    if(marker==0xffff)break;
                    if(marker==0xeeee){entry+=2;continue;}
                    add(pointer(entry),main[entry+4]);
                    entry+=16;
                }
            }
        }
        // $FDCC/$10006/$10114/$102xx: screen and world damage emissions.
        for(const auto& [begin,end]:std::array<std::pair<unsigned,unsigned>,4>{{
            {0x2bb5e,0x2bba8},{0x2bba8,0x2bbea},{0x2bbea,0x2bc34},{0x2bc34,0x2bc5c}
        }})for(unsigned entry=begin;entry<end;entry+=8)add(pointer(entry),main[entry+4]);
    }

    std::span<const Pose> entries() const { return poses; }

    bool permits(unsigned pose, unsigned color, SpriteOwner owner) const {
        if(!pose)return true;
        const auto& p=poses[pose-1];
        if(p.shared_shadow && owner!=SpriteOwner::object)return false;
        if(p.trail && owner!=SpriteOwner::missile_trail)return false;
        return p.palettes.test(color);
    }
};
}
