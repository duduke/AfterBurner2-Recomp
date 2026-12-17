#pragma once
#include "hwvideo/environment_art.hpp"

namespace Presentation {
// Presentation choices only. Coordinates are in native pixels along the
// observed horizon and perpendicular to it (positive toward the ground).
struct LivingSkies {
    enum Layer : unsigned { clouds=1, haze=2, storm=4, waves=8, reflections=16 };
    enum Light : unsigned { original, sunset, night };
    unsigned layers{};
    Light light{};
    bool operator==(const LivingSkies&)const=default;
    bool enabled()const{return layers || light!=original;}

    static uint32_t blend(uint32_t from,uint32_t to,float opacity){
        const unsigned a=unsigned(std::clamp(opacity,0.f,1.f)*256.f);
        constexpr unsigned rb=0x00ff00ff,g=0x0000ff00;
        return (from&0xff000000u) |
            ((((from&rb)*(256-a)+(to&rb)*a)>>8)&rb) |
            ((((from&g)*(256-a)+(to&g)*a)>>8)&g);
    }
    uint32_t illuminate(uint32_t color,float depth)const{
        const float near_edge=std::max(0.f,1.f-std::abs(depth)/62.f);
        if(light==sunset){
            color=blend(color,0x704775,.30f);
            color=blend(color,0xff9858,.69f*near_edge*near_edge);
        }else if(light==night){
            color=blend(color,0x07112f,.78f);
            color=blend(color,0x526995,.38f*near_edge);
        }
        if(layers&storm)color=blend(color,0x24334a,.42f);
        if(layers&haze){
            const unsigned tint=light==night?0x7986aa:light==sunset?0xffcd96:0xc6dbe6;
            color=blend(color,tint,.38f*near_edge*near_edge);
        }
        return color;
    }

    uint32_t surface(uint32_t color,const EnvironmentArt& art,float along,float depth,
                     uint64_t frame,int camera_x,bool water)const{
        color=illuminate(color,depth);
        // Horizontal maps tile every 512 texels. Each drift completes an
        // integer number of repeats before the bounded frame phase wraps.
        const float drift=float(frame&32767)/64.f;
        if(depth<0 && art.clouds && (layers&(clouds|storm))){
            const auto& light_map=art.clouds->premultiplied_luma;
            const float height=-depth;
            auto layer=[&](const EnvironmentTexture& map,float u,float base,float span){
                const float v=(height-base)/span;
                if(v<=0 || v>=1)return 0.f;
                const float feather=std::min({1.f,v*6.f,(1-v)*6.f});
                return (map.sample(u,255.f*(1-v))+128.f)*(feather/255.f);
            };
            if(layers&clouds){
                const float far_cloud=layer(light_map,along*1.05f+camera_x*.04f+drift*2,12,57);
                const float near_cloud=layer(light_map,-along*.69f+camera_x*.14f+drift*5+193,39,103);
                const unsigned tint=light==night?0x8294c3:light==sunset?0xffdfbf:0xf4f7ff;
                color=blend(color,tint,.63f*far_cloud+.53f*near_cloud);
            }
            if(layers&storm){
                // A slow, local glow inside the cloud bank avoids full-screen flashes.
                const float u=along*.88f+camera_x*.09f+drift*3;
                const float cover=layer(art.clouds->opacity,u,4,118);
                const float highlights=layer(light_map,u,4,118);
                const float pulse=std::max(0.f,1.f-std::abs(float(frame%434)-61.f)/16.f);
                const float glow=pulse*std::max(0.f,1.f-std::abs(along-65.f)/81.f);
                color=blend(color,0x172339,.84f*cover);
                color=blend(color,0xd1defe,highlights*.35f+glow*cover*.61f);
            }
        }
        if(water && depth>4 && (layers&(waves|reflections))){
            const float scale=64.f/(depth+36.f);
            const float ripple=art.ground.sample(along*scale+drift*3,depth*5.f-drift*7,true);
            if(layers&waves)color=blend(color,ripple>0?0xdef7ff:0x071d39,
                std::min(.22f,std::abs(ripple)*.005f));
            if(layers&reflections){
                const float spread=18.f+depth*.32f;
                const float path=std::max(0.f,1.f-std::abs(along-65.f+ripple*.3f)/spread);
                color=blend(color,light==sunset?0xffcb81:0xd0eafb,
                    path*path*std::clamp(.21f+ripple*.018f,0.f,.72f));
            }
        }
        return color;
    }
};
}
