#pragma once

#include "hwvideo/sprite_scene.hpp"
#include <array>
#include <vector>

namespace Presentation {

struct ShadowMask {
    static constexpr unsigned scale=8;
    unsigned width{},height{},bank{},pitch{};
    uint16_t offset{};
    std::vector<uint8_t> alpha,average;

    bool matches(std::span<const uint16_t,8> descriptor)const {
        const int step=int16_t((descriptor[2]>>1)|((descriptor[4]&0x1000)<<3))>>8;
        const unsigned delta=uint16_t(descriptor[1]-offset);
        return pitch && unsigned(std::abs(step))==pitch && ((descriptor[0]>>9)&7)==bank &&
            delta/pitch<height && (delta%pitch)*8<width;
    }
    unsigned sample(SpriteTexel source)const {
        const unsigned delta=uint16_t(source.address-offset);
        const unsigned x=(delta%pitch)*8+source.column,y=delta/pitch;
        if(x>=width || y>=height)return 0;
        if(source.x_phase==scale && source.y_phase==scale)return average[y*width+x];
        const unsigned sx=source.x_phase==scale?0:source.x_phase;
        const unsigned sy=source.y_phase==scale?0:source.y_phase;
        const unsigned cols=source.x_phase==scale?scale:1,rows=source.y_phase==scale?scale:1;
        unsigned sum=0;
        for(unsigned v=0;v<rows;++v)for(unsigned u=0;u<cols;++u)
            sum+=alpha[(y*scale+sy+v)*width*scale+x*scale+sx+u];
        return (sum+cols*rows/2)/(cols*rows);
    }
};

struct ShadowArt {
    struct Family {unsigned root;SpriteOwner owner;unsigned palette;};
    static constexpr std::array families{
        Family{0x11ea0,SpriteOwner::player_shadow,0xf1},
        Family{0x19040,SpriteOwner::missile_shadow,0x2c},
        Family{0x18ff0,SpriteOwner::missile_shadow,0x2c}};
    static constexpr unsigned lods=5;
    std::array<ShadowMask,families.size()*lods> masks;

    const ShadowMask* find(SpriteOwner owner,unsigned frame,std::span<const uint16_t,8> descriptor)const {
        for(unsigned i=0;i<families.size();++i){
            const auto [root,required,palette]=families[i];
            if(owner!=required || (descriptor[6]&255)!=palette || frame<root)continue;
            const unsigned delta=frame-root;
            if(delta>=lods*16 || delta%16)continue;
            const auto& mask=masks[i*lods+delta/16];
            return mask.matches(descriptor)?&mask:nullptr;
        }
        return nullptr;
    }
};

}
