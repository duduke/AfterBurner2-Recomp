#pragma once

#include "hwvideo/ground_horizon.hpp"
#include "hwvideo/projectile_art.hpp"
#include <cmath>
#include <optional>

namespace Presentation {

// Optional color passes use the published sprite geometry and live palette.
// The horizon's marker pens and sprite/road priorities stay in the board raster.
class EnvironmentDetail {
    struct AircraftShadow {
        int x{},y{},span{};
    };
    std::vector<uint8_t> horizon_slots,missile_mask,missile_blur,shadow_strength;
    unsigned width{};
    int left{},nx{},ny{};
    int shadow_nx{},shadow_ny{};
    std::optional<int> ground_edge;

    bool below_horizon(unsigned i) const {
        return ground_edge && shadow_nx*(int(i%width)+left)+shadow_ny*int(i/width)>*ground_edge+512;
    }

    static uint32_t mix(uint32_t a,uint32_t b,unsigned weight) {
        uint32_t result=0xff000000;
        for(unsigned shift:{0u,8u,16u})
            result|=((((a>>shift)&255)*(255-weight)+((b>>shift)&255)*weight+127)/255)<<shift;
        return result;
    }

    static float wave(float n) {
        const float position=n-std::floor(n);
        return 1.f-std::abs(position*2.f-1.f);
    }

    static bool airframe(float x,float y) {
        const float side=std::abs(x);
        // Narrow nose, separated engine nacelles, swept wings and tailplanes.
        const bool fuselage=y>-.88f && y<.72f && side<.12f+.09f*std::min(1.f,(y+.88f)*2.f);
        const bool nacelles=side>.14f && side<.31f && y>-.12f && y<.86f;
        const float wing_root=-.32f+side*.63f;
        const bool wings=side<1.f && y>wing_root && y<wing_root+.51f*(1.f-side);
        const float tail_root=.38f+side*.30f;
        const bool tail=side<.59f && y>tail_root && y<tail_root+.30f*(1.f-side);
        return fuselage || nacelles || wings || tail;
    }

    void paint_aircraft(const AircraftShadow& shape,unsigned top,unsigned bottom) {
        const float height=shape.span*.61f;
        const int margin=int(shape.span*1.25f)+2;
        const int min_x=std::max(left,shape.x-margin),max_x=std::min(left+int(width)-1,shape.x+margin);
        const int min_y=std::max(int(top),shape.y-margin),max_y=std::min(int(bottom),shape.y+margin);
        for(int y=min_y;y<=max_y;++y)for(int x=min_x;x<=max_x;++x){
            const float u=(shadow_ny*(x-shape.x)-shadow_nx*(y-shape.y))/(128.f*shape.span);
            const float v=(shadow_nx*(x-shape.x)+shadow_ny*(y-shape.y))/(128.f*height);
            unsigned samples=0;
            for(float dx:{-.075f,0.f,.075f})for(float dy:{-.13f,0.f,.13f})
                samples+=airframe(u+dx,v+dy);
            if(!samples)continue;
            const bool core=std::abs(u)<.34f && v>-.2f;
            auto& cell=shadow_strength[y*width+unsigned(x-left)];
            cell=std::max(cell,uint8_t(samples*(core?13:9)));
        }
    }

public:
    template<class Owner>
    void prepare(const GroundHorizon& ground,const EffectAssets& assets,std::span<const uint8_t> bank,
            std::span<const uint8_t> rom,std::span<const int> anchors,unsigned top,unsigned bottom,
            unsigned view_width,int native_left,uint8_t roll,bool horizon,bool shadows,Owner owner) {
        width=view_width;left=native_left;
        const auto normal=ground.normal(roll);nx=normal[0];ny=normal[1];
        horizon_slots.assign(horizon?bank.size()/16:0,0);
        missile_mask.assign(shadows?width*224:0,0);
        shadow_strength.assign(shadows?width*224:0,0);
        missile_blur.clear();
        ground_edge.reset();
        bool missiles=false;
        std::optional<AircraftShadow> aircraft;
        int64_t sum_x=0,sum_y=0,sum_xx=0,sum_xy=0,sum_yy=0,sky_x=0,sky_y=0;
        unsigned edge_count=0,sky_count=0;
        for(unsigned slot=0;slot<bank.size()/16;++slot){
            const auto words=bank.subspan(slot*16,16);
            if(words[0]&0x80)break;
            if(words[0]&0x50)continue;
            std::array<uint16_t,8> d;
            for(unsigned i=0;i<d.size();++i)d[i]=uint16_t(words[i*2]<<8|words[i*2+1]);
            const bool horizon_segment=(horizon || shadows) && ground.matches(d);
            if(horizon)horizon_slots[slot]=horizon_segment;
            if(!shadows)continue;
            const auto anchor=anchors.empty()?anchors:anchors.subspan(slot,1);
            if(horizon_segment){
                decode(words,rom,0,223,assets,[&](int x,unsigned y,uint16_t word,Effect) {
                    if((word&15)==14){
                        const int row=int(y);
                        sum_x+=x;sum_y+=row;sum_xx+=x*x;sum_xy+=x*row;sum_yy+=row*row;
                        ++edge_count;
                    }else if((word&15)==1){
                        sky_x+=x;sky_y+=y;++sky_count;
                    }
                },left,left+int(width)-1,anchor);
                continue;
            }
            const auto role=owner(slot);
            if(role==SpriteOwner::player_shadow && (d[6]&255)==0xf1){
                int x=d[2]&511;
                if(x<128 && !(d[4]&0x2000))x+=512;
                x=anchors.empty() || anchors[slot]==INT32_MIN ? x-190 : anchors[slot];
                const int y=int(d[0]&511)-256;
                const int span=std::clamp(int(15*512/std::max(64u,unsigned(d[4]&2047))),9,31);
                aircraft=AircraftShadow{x+(d[4]&0x2000?1:-1)*span/2,y,span};
            }
            if(role!=SpriteOwner::missile_shadow)continue;
            missiles=true;
            const unsigned from=top>2?top-2:0,to=std::min(223u,bottom+2);
            decode(words,rom,from,to,assets,[&](int x,unsigned y,uint16_t,Effect) {
                missile_mask[y*width+unsigned(x-left)]=1;
            },left,left+int(width)-1,anchor);
        }
        if(edge_count && sky_count){
            // The published strip can lag the live roll or cross a quadrant
            // boundary. Fit its ground-side band and orient it by the sky pen.
            const double x=double(sum_x)/edge_count,y=double(sum_y)/edge_count;
            const double xx=double(sum_xx)/edge_count-x*x,xy=double(sum_xy)/edge_count-x*y;
            const double yy=double(sum_yy)/edge_count-y*y;
            const double tangent=.5*std::atan2(2*xy,xx-yy);
            shadow_nx=int(std::lround(-128*std::sin(tangent)));
            shadow_ny=int(std::lround(128*std::cos(tangent)));
            const double separation=shadow_nx*(x-double(sky_x)/sky_count)+shadow_ny*(y-double(sky_y)/sky_count);
            if(std::abs(separation)>=256){
                if(separation<0){shadow_nx=-shadow_nx;shadow_ny=-shadow_ny;}
                ground_edge=int(std::lround(shadow_nx*x+shadow_ny*y));
            }
        }
        if(aircraft && ground_edge){
            // Cast the silhouette onto the ground-facing plane. The
            // original sprite still marks the aircraft's projected aim.
            const int marker=shadow_nx*aircraft->x+shadow_ny*aircraft->y;
            const int offset=std::max(0,*ground_edge+aircraft->span*210-marker);
            aircraft->x+=shadow_nx*offset/(128*128);
            aircraft->y+=shadow_ny*offset/(128*128);
            paint_aircraft(*aircraft,top,bottom);
        }
        if(!missiles)return;
        // Accumulate the small penumbra only around decoded shadow pixels.
        missile_blur.assign(width*224,0);
        for(int y=std::max(0,int(top)-1);y<=std::min(223,int(bottom)+1);++y)
            for(int x=0;x<int(width);++x){
                if(!missile_mask[y*width+x])continue;
                for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                    if(x+dx<0 || x+dx>=int(width) || y+dy<0 || y+dy>=224)continue;
                    missile_blur[(y+dy)*width+x+dx]+=(dx?1:2)*(dy?1:2);
                }
            }
    }

    uint32_t horizon_color(uint32_t color,unsigned slot,unsigned pen,int x,unsigned y) const {
        if(slot>=horizon_slots.size() || !horizon_slots[slot])return color;
        const float tangent=(ny*x-nx*int(y))/128.f;
        const float normal=(nx*x+ny*int(y))/128.f;
        const float haze=wave(tangent*.021f+wave(normal*.071f)*.34f);
        const float wisps=wave(tangent*.047f+normal*.17f+wave(tangent*.011f)*.6f);
        const unsigned strength=std::min(pen,15u-pen);
        const float grain=wave(tangent*.214f+normal*.317f);
        const int contrast=int((haze*.65f+wisps*.27f+grain*.08f-.46f)*float(9*strength));
        const unsigned r=(color>>16)&255,g=(color>>8)&255,b=color&255;
        const unsigned light=std::max({r,g,b});
        uint32_t result=0xff000000;
        for(unsigned shift:{0u,8u,16u}){
            const int component=int((color>>shift)&255);
            const int tint=shift==0?2:shift==8?1:0;
            result|=unsigned(std::clamp(component+contrast*int(48+light)/303+tint*int(strength)/3,0,255))<<shift;
        }
        return result;
    }

    uint32_t ground_color(uint32_t color,unsigned i,uint16_t index,uint8_t priority) const {
        if(shadow_strength.empty() || priority)return color;
        const unsigned fringe=!missile_blur.empty() && !missile_mask[i]?missile_blur[i]*5:0;
        const unsigned strength=std::max(unsigned(shadow_strength[i]),fringe);
        if(!strength)return color;
        const bool road=index>=0x1700 && index<0x1710;
        // The flat water fill can use the same palette range as sky.
        // Accept it only on the ground-facing side of the observed strip.
        const bool ground_fill=index>=0x1720 && index<0x1740;
        return (road || ground_fill) && below_horizon(i)?mix(color,0xff162638,strength):color;
    }

    uint32_t water_color(uint32_t color,unsigned i) const {
        const unsigned strength=shadow_strength[i];
        return strength && below_horizon(i)?mix(color,0xff162638,strength):color;
    }

    uint32_t missile_color(uint32_t base,uint32_t shadow,unsigned i) const {
        const unsigned coverage=missile_blur.empty()?0:missile_blur[i];
        return coverage>=16 || !coverage?shadow:mix(base,shadow,64+coverage*11);
    }
};
}
