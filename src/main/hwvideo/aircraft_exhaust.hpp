#pragma once

#include "hwvideo/player_aircraft.hpp"
#include "hwvideo/sprite_scene.hpp"
#include <cmath>
#include <limits>

namespace Presentation {

enum class ExhaustAlignment { absent, aligned, needs_selector, unmatched };

// Identify the existing player flame pair by ROM assets and palette, then
// associate each sprite with its original nozzle before shifting its draw.
inline ExhaustAlignment align_aircraft_exhaust(std::span<const uint8_t> bank,std::span<const uint8_t> rom,
        const EffectAssets& assets,std::span<const int> anchors,const AircraftExhaust& nozzles,
        std::vector<SpriteShift>& shifts,std::array<size_t,2>& slots,bool& inside_native,bool allow_selector=false){
    struct Flame {
        size_t slot{};
        std::array<float,2> distance{},center_distance{};
        std::array<ExhaustPoint,2> nearest{};
        std::array<unsigned,2> nearest_count{};
        int left=320,right=-1;
    };
    std::array<Flame,2> flames{};
    unsigned count=0;
    for(size_t slot=0;slot<bank.size()/16;++slot){
        const auto descriptor=bank.subspan(slot*16,16);
        std::array<uint16_t,8> words{};
        for(unsigned i=0;i<8;++i)words[i]=uint16_t(descriptor[2*i])<<8|descriptor[2*i+1];
        if(words[0]&0x8000)break;
        if((words[0]&0x5000) || (words[6]&255)!=0x80 || assets.identify(words)!=Effect::afterburner)continue;
        if(count==flames.size())return ExhaustAlignment::unmatched;
        auto& flame=flames[count++];flame.slot=slot;
        flame.distance.fill(std::numeric_limits<float>::infinity());
        float total_x=0,total_y=0;
        unsigned pixels=0;
        decode(descriptor,rom,0,223,assets,[&](int x,unsigned y,uint16_t,Effect){
            total_x+=x+.5f;total_y+=y+.5f;++pixels;
            flame.left=std::min(flame.left,x);flame.right=std::max(flame.right,x);
            for(unsigned side=0;side<2;++side){
                const auto point=nozzles[side].native;
                const float dx=x+.5f-point.x,dy=y+.5f-point.y;
                const float distance=dx*dx+dy*dy;
                if(distance<flame.distance[side]){
                    flame.distance[side]=distance;
                    flame.nearest[side]={};flame.nearest_count[side]=0;
                }
                if(distance==flame.distance[side]){
                    flame.nearest[side].x+=x+.5f;flame.nearest[side].y+=y+.5f;++flame.nearest_count[side];
                }
            }
        },-160,479,anchors.empty()?std::span<const int>{}:anchors.subspan(slot,1));
        if(!pixels)return ExhaustAlignment::unmatched;
        for(unsigned side=0;side<2;++side){
            const auto point=nozzles[side].native;
            const float dx=total_x/pixels-point.x,dy=total_y/pixels-point.y;
            flame.center_distance[side]=dx*dx+dy*dy;
        }
    }
    if(!count)return ExhaustAlignment::absent;
    const auto score=[](const Flame& flame,unsigned side){
        return flame.distance[side]+.01f*flame.center_distance[side];
    };
    constexpr float max_distance=12.f*12.f;
    // A bank transition can publish only one flame. Only the HD renderer
    // has a mouth registration for it. Never synthesize the absent partner.
    if(count==1){
        const auto& flame=flames[0];
        if(!allow_selector || std::min(flame.distance[0],flame.distance[1])>max_distance)return ExhaustAlignment::unmatched;
        slots={flame.slot,SIZE_MAX}; // The selector, not proximity, determines the side.
        return ExhaustAlignment::needs_selector;
    }
    const float same=score(flames[0],0)+score(flames[1],1);
    const float reversed=score(flames[0],1)+score(flames[1],0);
    const bool swap=same>reversed;
    // On the first boost frame both objects can still have stale positions.
    // Never shift these native pixels. HD must confirm both object identities.
    if(same==reversed || flames[0].distance[swap]>max_distance || flames[1].distance[!swap]>max_distance){
        if(!allow_selector)return ExhaustAlignment::unmatched;
        slots={flames[0].slot,flames[1].slot};
        return ExhaustAlignment::needs_selector;
    }
    shifts.assign(bank.size()/16,{});
    inside_native=true;
    for(unsigned side=0;side<2;++side){
        const auto& flame=flames[side^unsigned(swap)];
        const auto closest=flame.nearest[side];const auto n=flame.nearest_count[side];
        const auto art=nozzles[side].art;
        // Tiny ROM LODs do not preserve every nozzle pixel. Attach the visible
        // base nearest to the original nozzle at this LOD, not its float proxy.
        shifts[flame.slot]={int(std::lround(art.x-closest.x/n)),int(std::lround(art.y-closest.y/n))};
        slots[side]=flame.slot;
        inside_native&=flame.left+shifts[flame.slot].x>=0 && flame.right+shifts[flame.slot].x<320;
    }
    return ExhaustAlignment::aligned;
}

}
