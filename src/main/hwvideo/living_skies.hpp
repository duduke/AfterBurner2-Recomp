#pragma once
#include "hwvideo/environment_art.hpp"

namespace Presentation {
// Accumulate distance in board time, independent of display refresh and
// partial raster clips. All three water bands repeat after 512 texels.
struct OceanTravel {
    static constexpr unsigned units=448,period=512*units;
    unsigned distance{};
    void advance(uint64_t frames,uint16_t airspeed){
        const unsigned speed=unsigned(std::max(0,int(int16_t(airspeed))));
        distance=unsigned((distance+(frames%period)*speed)%period);
    }
    float offset()const{return float(distance)/units;}
};

// Presentation choices only. Coordinates are in native pixels along the
// observed horizon and perpendicular to it (positive toward the ground).
struct LivingSkies {
    enum Layer : unsigned { clouds=1, haze=2, storm=4, waves=8, reflections=16 };
    enum Light : unsigned { original, sunset, night };
    enum Sea : unsigned { by_stage, pacific, tropical, rough, sunset_ocean };
    unsigned layers{};
    Light light{};
    Sea sea{};
    bool operator==(const LivingSkies&)const=default;
    bool enabled()const{return layers || light!=original;}

    // SceneClip carries the zero-based sequence position. Only the fitted
    // ocean consumes this setting, so land and custom backdrops keep their art.
    LivingSkies for_stage(unsigned index)const{
        auto result=*this;
        if(sea==by_stage){
            if(index<4)result.sea=tropical;
            else if(index<13)result.sea=pacific;
            else if(index<22)result.sea=rough;
            else result.sea=sunset_ocean;
        }
        return result;
    }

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

    // A seamless field of crossing swells. Bake the expensive harmonics
    // once and filter the slopes in the projected water plane.
    struct WaterFields { EnvironmentTexture slopes,currents; };
    static const WaterFields& swell_map(){
        static const WaterFields field=[]{
            WaterFields map;
            std::array<float,512> sine{};
            for(unsigned i=0;i<512;++i)sine[i]=std::sin(i*.0122718463f);
            for(int y=0;y<256;++y)for(int x=0;x<512;++x){
                const auto wave=[&](int u,int v,int phase){
                    return sine[(u*x+2*v*y+phase)&511];
                };
                const int bend=int(32*wave(2,1,33)+22*wave(3,-2,167)+11*wave(6,4,90));
                const float current=50*wave(1,2,bend)+37*wave(-3,1,2*bend+140)+
                    24*wave(5,3,3*bend+27)+14*wave(7,-5,bend+213);
                map.currents.values[y*512+x]=uint8_t(128+current);
                // Long wind rows broken into uneven ridges by cross seas.
                const int warp=int(18*wave(4,3,bend)+13*wave(6,-4,53)+8*wave(9,7,75));
                const float slope=35*wave(2,10,warp)+29*wave(-3,16,2*warp+121)+
                    23*wave(7,21,3*warp+60)+17*wave(-10,29,4*warp+311)+
                    13*wave(18,38,4*warp+7)+10*wave(-25,49,5*warp+41);
                map.slopes.values[y*512+x]=uint8_t(128+slope);
            }
            return map;
        }();
        return field;
    }
    uint32_t ocean(uint32_t color,float along,float depth,uint64_t frame,int camera_x,float travel)const{
        // Inverse perspective makes a crest accelerate and move outwards
        // as it approaches the camera. Travel moves the whole surface even
        // with wind ripples off. Apply it before scaling each frequency.
        const float drift=(layers&waves)?float(frame&32767)/64.f:0.f;
        const float scale=90.f/(depth+42.f);
        const float u=along*scale*1.25f+camera_x*.125f;
        const float v=-96.f*scale-travel;
        const auto& field=swell_map();
        const float current=field.currents.sample(u,v,true)/128.f;
        const bool calm=sea==pacific,coast=sea==tropical,heavy=sea==rough;
        const bool warm=sea==sunset_ocean && light!=night;
        // Half-frequency swells still tile over the 512-texel travel cycle.
        const float swell=heavy?field.slopes.sample(.72f*u,.5f*v-drift*3,true)*1.38f:
            field.slopes.sample(u,v-drift*2,true)*(calm?.78f:1.f);
        const float chop=field.slopes.sample(2.1f*u+drift,1.5f*v+drift*3+current*6,true);
        const float proximity=std::clamp(depth/95.f,0.f,1.f);
        const float detail=field.slopes.sample(4.3f*u-drift*2,2.f*v-drift*5+swell*.045f,true);
        const float slope=(swell+(chop*(.12f+.58f*proximity)+detail*.45f*proximity)*
            (calm?.62f:heavy?1.18f:1.f))*.011f;
        const float contrast=std::clamp(depth/42.f,0.f,1.f);
        const uint32_t deep=coast?0x056a80:heavy?0x102b40:warm?0x142b53:0x043654;
        const uint32_t shallows=coast?0x34d9bc:heavy?0x3a7380:calm?0x136696:0x079e9e;
        auto water=blend(warm?0xffab8393:0xff679cad,deep,proximity);
        water=blend(water,current>0?shallows:0x021733,contrast*std::abs(current)*.85f);
        water=blend(water,color,.10f);
        water=blend(water,slope>0?0x64b6c6:0x001630,contrast*std::abs(slope)*.73f);
        // Narrow, intermittent wind lanes stretch along the flight path.
        // Keep their length in world space so the jet overtakes them.
        if(layers&waves){
            const float streak=field.slopes.sample(6*u+current*9+drift,.5f*v-drift,true);
            const float spray=std::clamp((streak-24.f)*.018f,0.f,1.f);
            water=blend(water,0xc7f4ef,spray*proximity*proximity*(calm?.15f:.35f));
        }
        // Break only the steep faces. Fine chop splits each foam line,
        // fading out before individual crests become subpixel specks.
        const float crest=std::clamp((swell+chop*.48f+current*18.f-(coast?35.f:heavy?32.f:43.f))*.034f,0.f,1.f);
        const float foam=crest*std::clamp(.67f+detail*.012f,0.f,1.f);
        water=blend(water,0xe1f8f6,contrast*proximity*foam*(calm?.55f:1.f));
        water=illuminate(water,depth);
        // A soft, low-frequency cover field drifts with the cloud layer.
        // Shade the foam too and dim the sun glitter under cloud cover.
        float shade=0;
        if(layers&(clouds|storm)){
            const float wind=float(frame&32767)/64.f;
            const float cover=field.currents.sample(.68f*u+wind*2+185,.5f*v-wind+78,true);
            const float t=std::clamp((cover+24.f)/88.f,0.f,1.f);
            shade=t*t*(3-2*t)*contrast*((layers&storm)?.50f:.34f);
            water=blend(water,0x061830,shade);
        }
        if(layers&reflections){
            // The light stays in horizon space while moving facets catch it.
            const float shimmer=float(frame&32767)/32.f;
            const float facet=field.slopes.sample(3*u+shimmer,2*v-shimmer,true);
            const float path=std::max(0.f,1.f-std::abs(along-65.f+chop*.23f+current*13)/(25.f+depth*.52f));
            const float glint=std::clamp(.26f+contrast*(slope*.68f+facet*.009f),0.f,1.f);
            water=blend(water,(warm || light==sunset)?0xffb369:light==night?0x789ccd:0xfff6dc,
                path*path*(.11f+.89f*glint*glint)*(1.f-shade)*(warm?1.5f:1.f));
        }
        // Fade the entire lit surface, including highlights, into the rim.
        const float visibility=std::clamp(depth/((layers&haze)?42.f:24.f),0.f,1.f);
        if(visibility>=1.f)return water;
        return blend(illuminate(warm?0xffe7aa8b:0xff85aebe,0),water,visibility*visibility*(3-2*visibility));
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
