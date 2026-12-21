#pragma once

#include "hwvideo/ground_horizon.hpp"
#include "hwvideo/living_skies.hpp"
#include "hwvideo/projectile_art.hpp"
#include "hwvideo/shadow_art.hpp"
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
    std::vector<GroundHorizon::Profile::Ends> ground_columns;
    std::array<GroundHorizon::Profile::Ends,224> ground_rows;
    unsigned width{};
    int left{},nx{},ny{},haze_edge{};
    std::optional<int> ground_edge,sky_edge;
    const EnvironmentArt* art{};
    LivingSkies skies{};
    bool sea{};
    // On mixed coastlines the fill is sand. Accumulate the native water
    // footprints separately so other scenery and the beach stay intact.
    std::vector<unsigned> shore;
    uint32_t edge_color{},fill_color{};
    float rim_x_axis{},rim_y_axis{},waterline{},travel{};
    float rim_depth(int x,int y)const{return rim_x_axis*x+rim_y_axis*y-waterline;}
    float along_rim(int x,int y)const{return rim_y_axis*(x-160)-rim_x_axis*(y-112);}

    static uint32_t shade(uint32_t color,float amount) {
        const unsigned brightness=std::max({color&255,(color>>8)&255,(color>>16)&255});
        const int delta=int(std::lround(amount*(.42f+.58f*brightness/255.f)));
        uint32_t result=color&0xff000000;
        for(unsigned shift:{0u,8u,16u})
            result|=unsigned(std::clamp(int((color>>shift)&255)+delta,0,255))<<shift;
        return result;
    }

    static bool beyond_marker(const GroundHorizon::Profile::Ends& markers,int coordinate) {
        const int direction=markers.direction();
        return direction==0 || (direction>0?coordinate>markers.ground_max:coordinate<markers.ground_min);
    }

    bool below_horizon(unsigned i) const {
        const int x=int(i%width),y=int(i/width);
        return ground_edge && nx*(x+left)+ny*y>*ground_edge &&
            beyond_marker(ground_rows[y],x) && beyond_marker(ground_columns[x],y);
    }

    static uint32_t mix(uint32_t a,uint32_t b,unsigned weight) {
        uint32_t result=0xff000000;
        for(unsigned shift:{0u,8u,16u})
            result|=((((a>>shift)&255)*(255-weight)+((b>>shift)&255)*weight+127)/255)<<shift;
        return result;
    }

    static float smooth_wave(float n) {
        const float position=n-std::floor(n);
        const float t=1.f-std::abs(position*2.f-1.f);
        return t*t*(3.f-2.f*t);
    }

    static bool airframe(float x,float y) {
        const float side=std::abs(x);
        // Planform of the HD Tomcat: tapered forebody, separated nacelles,
        // swept wings with clipped tips, and distinct horizontal stabilizers.
        const bool fuselage=y>-.98f && y<.59f && side<std::min(.204f,(y+.98f)*.36f);
        const bool nacelles=std::abs(side-.226f)<.097f && y>-.24f && y<.89f;
        const float wing_root=-.37f+side*.65f;
        const bool wings=side<.98f && y>wing_root && y<wing_root+.53f-.42f*side;
        const float tail_root=.38f+side*.40f;
        const bool tail=side<.62f && y>tail_root && y<tail_root+.32f-.34f*side;
        return fuselage || nacelles || wings || tail;
    }

    static uint32_t cast_shadow(uint32_t color,unsigned strength) {
        // Keep surface texture and hue through the penumbra. A slightly
        // cooler attenuation matches the slate shadows on the HD airframe.
        uint32_t result=0xff000000;
        for(unsigned shift:{0u,8u,16u}) {
            const unsigned loss=strength*(shift==0?7u:shift==8?8u:9u)/9;
            result|=((((color>>shift)&255)*(255-loss)+127)/255)<<shift;
        }
        return result;
    }

    void paint_aircraft(const AircraftShadow& shape,unsigned top,unsigned bottom) {
        const float height=shape.span*.68f;
        const int margin=int(shape.span*1.25f)+2;
        const int min_x=std::max(left,shape.x-margin),max_x=std::min(left+int(width)-1,shape.x+margin);
        const int min_y=std::max(int(top),shape.y-margin),max_y=std::min(int(bottom),shape.y+margin);
        for(int y=min_y;y<=max_y;++y)for(int x=min_x;x<=max_x;++x){
            const float u=(ny*(x-shape.x)-nx*(y-shape.y))/(128.f*shape.span);
            const float v=(nx*(x-shape.x)+ny*(y-shape.y))/(128.f*height);
            unsigned samples=0;
            for(float dx:{-.075f,0.f,.075f})for(float dy:{-.13f,0.f,.13f})
                samples+=airframe(u+dx,v+dy);
            if(!samples)continue;
            const float core=std::clamp((.47f-std::abs(u))*3.f,0.f,1.f);
            auto& cell=shadow_strength[y*width+unsigned(x-left)];
            cell=std::max(cell,uint8_t(std::lround(samples*(11.f+5.f*core))));
        }
    }

    void paint_mask(const ShadowMask& mask,std::span<const uint8_t> descriptor,std::span<const uint8_t> rom,
            const EffectAssets& assets,std::span<const int> anchor,unsigned top,unsigned bottom,
            std::optional<std::array<int,2>> aircraft_shift) {
        struct ShadowPixel {int x,y;uint8_t alpha;};
        std::vector<ShadowPixel> pixels;
        int nearest=INT32_MAX;
        decode(descriptor,rom,0,223,assets,[&](int x,unsigned y,uint16_t,Effect,unsigned,SpriteTexel texel){
            const auto alpha=mask.sample(texel);
            if(!alpha)return;
            pixels.push_back({x,int(y),uint8_t(alpha)});
            nearest=std::min(nearest,nx*x+ny*int(y));
        },left,left+int(width)-1,anchor);
        if(pixels.empty())return;
        const int offset=std::max(0,*ground_edge+256-nearest);
        const int norm=nx*nx+ny*ny;
        if(!norm)return;
        // Shift the whole decoded footprint along the measured normal. A
        // queued marker can be on the sky side during a steep bank. Aircraft
        // use the same ground displacement as the existing cast silhouette.
        const int dx=aircraft_shift?(*aircraft_shift)[0]:int(std::lround(double(nx)*offset/norm));
        const int dy=aircraft_shift?(*aircraft_shift)[1]:int(std::lround(double(ny)*offset/norm));
        for(const auto& p:pixels){
            const int x=p.x+dx,y=p.y+dy;
            if(x<left || x>=left+int(width) || y<int(top) || y>int(bottom))continue;
            const unsigned i=y*width+unsigned(x-left);
            if(below_horizon(i))shadow_strength[i]=std::max(shadow_strength[i],p.alpha);
        }
    }

public:
    // Keep the marker's ground depth, but remove lateral drift in the
    // rolled view. Allow room for the fuselage and the soft footprint.
    static std::array<int,2> project_shadow(std::array<int,2> marker,
            std::optional<std::array<int,2>> source,int nx,int ny,int edge,int span){
        const int norm=nx*nx+ny*ny;
        if(!norm)return marker;
        const auto origin=source.value_or(marker);
        const int depth=nx*origin[0]+ny*origin[1];
        const int target=std::max({nx*marker[0]+ny*marker[1],edge+span*190,
            depth+(source?128*(34+span):0)});
        const double distance=double(target-depth)/norm;
        return {origin[0]+int(std::lround(nx*distance)),origin[1]+int(std::lround(ny*distance))};
    }

    void artwork(const EnvironmentArt* value,LivingSkies options={}){art=value;skies=options;}
    void begin_surface(uint32_t edge,uint32_t fill,float offset){
        travel=offset;
        edge_color=skies.illuminate(edge,0);
        fill_color=fill;
    }
    bool enable_sea(std::span<const uint8_t> words,std::span<const uint8_t> rom,
            const EffectAssets& assets,std::span<const int> anchor){
        if(!sky_edge)return false;
        const int blue=fill_color&255,red=(fill_color>>16)&255;
        if(blue>red+12){sea=true;return true;}
        if(red<=blue+12)return false;
        if(shore.empty())shore.assign((width+1)*225,0);
        decode(words,rom,0,223,assets,[&](int x,unsigned y,uint16_t,Effect){
            shore[(y+1)*(width+1)+unsigned(x-left)+1]=1;
        },left,left+int(width)-1,anchor);
        return true;
    }
    void finish_shore(){
        if(shore.empty())return;
        // Summed area of the union, including the rows outside partial clips.
        for(unsigned y=1;y<=224;++y){
            unsigned sum=0;
            for(unsigned i=y*(width+1)+1,end=i+width;i<end;++i){
                sum+=shore[i];
                shore[i]=sum+shore[i-width-1];
            }
        }
    }
    bool horizon_slot(unsigned slot) const {
        return slot<horizon_slots.size() && horizon_slots[slot];
    }

    template<class Owner>
    void prepare(const GroundHorizon& ground,const EffectAssets& assets,std::span<const uint8_t> bank,
            std::span<const uint8_t> rom,std::span<const int> anchors,unsigned top,unsigned bottom,
            unsigned view_width,int native_left,uint8_t roll,bool horizon,bool shadows,Owner owner,
            std::span<const ShadowMask* const> shadow_masks={},
            std::optional<std::array<int,2>> shadow_source={}) {
        sea=false;edge_color=0;shore.clear();
        width=view_width;left=native_left;
        const auto normal=ground.normal(roll);nx=normal[0];ny=normal[1];
        haze_edge=nx*160+ny*112;
        horizon_slots.assign(horizon?bank.size()/16:0,0);
        missile_mask.assign(shadows?width*224:0,0);
        shadow_strength.assign(shadows?width*224:0,0);
        if(shadows) {
            ground_rows.fill({});
            ground_columns.assign(width,{});
        }
        missile_blur.clear();
        ground_edge.reset();
        sky_edge.reset();
        bool missiles=false;
        std::optional<AircraftShadow> aircraft;
        int64_t sum_x=0,sum_y=0,sum_xx=0,sum_xy=0,sum_yy=0,sky_x=0,sky_y=0;
        int64_t rim_x=0,rim_y=0;
        unsigned rim_count=0,edge_count=0,sky_count=0;
        for(unsigned slot=0;slot<bank.size()/16;++slot){
            const auto words=bank.subspan(slot*16,16);
            if(words[0]&0x80)break;
            if(words[0]&0x50)continue;
            std::array<uint16_t,8> d;
            for(unsigned i=0;i<d.size();++i)d[i]=uint16_t(words[i*2]<<8|words[i*2+1]);
            const bool horizon_segment=(horizon || shadows) && ground.matches(d);
            if(horizon)horizon_slots[slot]=horizon_segment;
            const auto anchor=anchors.empty()?anchors:anchors.subspan(slot,1);
            if(horizon_segment){
                decode(words,rom,0,223,assets,[&](int x,unsigned y,uint16_t word,Effect) {
                    if(shadows) {
                        ground_rows[y].pixel(x-left,word&15);
                        ground_columns[x-left].pixel(y,word&15);
                    }
                    if((word&15)==14){
                        const int row=int(y);
                        sum_x+=x;sum_y+=row;sum_xx+=x*x;sum_xy+=x*row;sum_yy+=row*row;
                        ++edge_count;
                    }else if((word&15)==13){
                        rim_x+=x;rim_y+=y;++rim_count;
                    }else if((word&15)==1){
                        sky_x+=x;sky_y+=y;++sky_count;
                    }
                },left,left+int(width)-1,anchor);
                continue;
            }
            if(!shadows)continue;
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
            if(slot<shadow_masks.size() && shadow_masks[slot])continue;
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
            const double fit_x=-std::sin(tangent),fit_y=std::cos(tangent);
            const double separation=fit_x*(x-double(sky_x)/sky_count)+fit_y*(y-double(sky_y)/sky_count);
            if(std::abs(separation)>=2){
                const double facing=separation<0?-128:128;
                nx=int(std::lround(facing*fit_x));
                ny=int(std::lround(facing*fit_y));
                haze_edge=int(std::lround(nx*x+ny*y));
                // Pen 14 spans a broad ground band. Pen 13 is the last
                // narrow sky band, roughly two native pixels across.
                // Keep the unrounded fit for shading. A single 1/128
                // normal step can move a widescreen edge by two pixels.
                rim_x_axis=float(facing*fit_x/128.);
                rim_y_axis=float(facing*fit_y/128.);
                waterline=rim_count?(rim_x_axis*rim_x+rim_y_axis*rim_y)/rim_count+1.f:
                    float(rim_x_axis*x+rim_y_axis*y);
                sky_edge=int(std::lround((nx*double(sky_x)+ny*double(sky_y))/sky_count));
                if(shadows) {
                    // Widen the rejection margin for a ragged or partially
                    // clipped strip. Local ordered markers still veto leaks.
                    const double variance=fit_x*fit_x*xx+2*fit_x*fit_y*xy+fit_y*fit_y*yy;
                    const double margin=std::max(4.,2.*std::sqrt(std::max(0.,variance)));
                    ground_edge=haze_edge+int(std::lround(128*margin));
                }
            }
        }
        std::optional<std::array<int,2>> aircraft_shift;
        if(aircraft && ground_edge){
            const auto center=project_shadow({aircraft->x,aircraft->y},shadow_source,
                nx,ny,*ground_edge,aircraft->span);
            aircraft_shift=std::array{center[0]-aircraft->x,center[1]-aircraft->y};
            aircraft->x=center[0];
            aircraft->y=center[1];
            paint_aircraft(*aircraft,top,bottom);
        }
        if(shadows && ground_edge)for(unsigned slot=0;slot<shadow_masks.size();++slot){
            if(!shadow_masks[slot])continue;
            const auto anchor=anchors.empty()?anchors:anchors.subspan(slot,1);
            paint_mask(*shadow_masks[slot],bank.subspan(slot*16,16),rom,assets,anchor,top,bottom,
                owner(slot)==SpriteOwner::player_shadow?aircraft_shift:std::nullopt);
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

    uint32_t horizon_color(uint32_t color,unsigned slot,unsigned pen,int x,unsigned y,
            std::optional<uint32_t> sky={},uint64_t frame=0,int camera_x=0) const {
        if(!horizon_slot(slot))return color;
        const float tangent=(ny*(x-160)-nx*(int(y)-112))/128.f;
        const float normal=(nx*x+ny*int(y)-haze_edge)/128.f;
        if(art){
            // Use the observed edge, even when the board has already queued
            // a steeper bank than the strip currently on screen.
            const float envelope=float(std::min(pen,15u-pen))/7.f;
            const float v=220.f+normal*4.f;
            auto haze=shade(color,art->horizon.sample(256.f+tangent*1.18f,v)*envelope*.85f);
            if(skies.enabled() && (color&0xffffff))haze=skies.illuminate(haze,normal);
            if(edge_color && sky_edge && pen>=11){
                const float depth=rim_depth(x,int(y));
                if(depth< -2.f)return LivingSkies::blend(haze,edge_color,(depth+5.f)/3.f);
                const auto surface=sea?skies.ocean(fill_color,along_rim(x,y),std::max(0.f,depth),frame,camera_x,travel):
                    skies.illuminate(fill_color,depth);
                return LivingSkies::blend(edge_color,surface,(depth+1.6f)/3.2f);
            }
            if(!sky || pen>=9)return haze;
            const float t=std::clamp((float(pen)-1.f)/8.f,0.f,1.f);
            return mix(*sky,haze,unsigned(std::lround(255.f*t*t*(3.f-2.f*t))));
        }
        const float haze=smooth_wave(tangent*.0071f+smooth_wave(normal*.035f)*.33f);
        const float wisps=smooth_wave(normal*.122f+smooth_wave(tangent*.014f)*.53f);
        const float fine=smooth_wave(normal*.24f+tangent*.017f);
        const unsigned strength=std::min(pen,15u-pen);
        const int contrast=int(std::lround((haze*.46f+wisps*.44f+fine*.10f-.43f)*float(9*strength)));
        const unsigned r=(color>>16)&255,g=(color>>8)&255,b=color&255;
        const unsigned light=std::max({r,g,b});
        uint32_t result=0xff000000;
        for(unsigned shift:{0u,8u,16u}){
            const int component=int((color>>shift)&255);
            const int tint=shift==0?6:shift==8?3:0;
            result|=unsigned(std::clamp(component+contrast*int(64+light)/319+tint*int(strength)/4,0,255))<<shift;
        }
        return result;
    }

    uint32_t surface_color(uint32_t color,unsigned i,uint16_t index,uint8_t priority,
            uint64_t frame,int camera_x) const {
        if(!art || priority)return color;
        const bool road=index>=0x1700 && index<0x1710;
        const bool exterior=index>=0x1720 && index<0x1740;
        if(!road && !exterior)return color;
        const int x=int(i%width)+left,y=int(i/width);
        const float tangent=(ny*(x-160)-nx*(y-112))/128.f;
        const float distance=(nx*x+ny*y-haze_edge)/128.f;
        if(sea && distance>=0 && (color&255)>((color>>16)&255)+12){
            const float depth=rim_depth(x,y);
            return skies.ocean(fill_color,along_rim(x,y),std::max(0.f,depth),frame,camera_x,travel);
        }
        if(!shore.empty() && distance>0){
            const int col=x-left;
            const unsigned x0=std::max(0,col-9),x1=std::min(int(width),col+10);
            const unsigned y0=std::max(0,y-9),y1=std::min(224,y+10);
            const auto at=[&](unsigned a,unsigned b){return shore[b*(width+1)+a];};
            const unsigned area=at(x1,y1)+at(x0,y0)-at(x1,y0)-at(x0,y1);
            if(area){
                const float depth=std::max(0.f,rim_depth(x,y));
                const float along=along_rim(x,y);
                const float coverage=float(area)/((x1-x0)*(y1-y0));
                const float noise=LivingSkies::swell_map().slopes.sample(along,depth+travel,true);
                const float t=std::clamp((coverage-.18f)*2.f+noise*.002f,0.f,1.f);
                if(t>0){
                    const auto water=skies.ocean(0xff175779,along,depth,frame,camera_x,travel);
                    const auto foam=skies.illuminate(0xffe5f5eb,depth);
                    return LivingSkies::blend(color,LivingSkies::blend(water,foam,(1-t)*.84f),t*t*(3-2*t));
                }
            }
        }
        auto finish=[&](uint32_t shaded){
            if(!skies.enabled() || !(color&0xffffff))return shaded;
            // Only blue-dominant exterior fills below the observed strip can
            // receive a water treatment. Exclude roads and foreground tiles.
            const bool water=exterior && sky_edge && distance>4.f &&
                (color&255)>((color>>16)&255)+16 && (color&255)>=((color>>8)&255);
            return skies.surface(shaded,*art,tangent,distance,frame,camera_x,water);
        };
        if(road || distance>4.f){
            const float depth=std::max(0.f,distance);
            const float u=tangent*(.72f+25.f/(depth+24.f))+float(camera_x)*.0625f;
            const float v=depth*1.5f-float(frame&255u);
            const float detail_strength=std::clamp(depth/42.f,.28f,1.f);
            return finish(shade(color,art->ground.sample(u,v,true)*detail_strength*1.22f));
        }
        if(distance>=0.f)return finish(color);
        const auto sky=shade(color,art->sky.sample(256.f+tangent*.9f,-distance*1.9f)*.94f);
        if(!sky_edge || !art->clouds)return finish(sky);
        // Measure cloud height from the sky-side marker, so the cloud deck
        // sits above the whole haze strip and follows the currently drawn roll.
        const float altitude=(*sky_edge-nx*x-ny*y)/128.f;
        if(altitude<=2.f || altitude>=30.f)return finish(sky);
        const float u=256.f+tangent*1.25f+float(camera_x)*.015625f;
        const float v=(30.f-altitude)*(255.f/28.f);
        const auto& clouds=*art->clouds;
        const float opacity=clouds.opacity.sample(u,v)+128.f;
        if(opacity<2.f)return finish(sky);
        const float luma=(clouds.premultiplied_luma.sample(u,v)+128.f)/opacity;
        const unsigned daylight=std::max({sky&255,(sky>>8)&255,(sky>>16)&255});
        const float illumination=std::clamp((float(daylight)-25.f)/180.f,0.f,1.f);
        const auto cloud=mix(sky,0xfff1f3f3,unsigned((65.f+174.f*luma)*illumination));
        return finish(mix(sky,cloud,unsigned(opacity*.76f)));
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
        return (road || ground_fill) && below_horizon(i)?cast_shadow(color,strength):color;
    }

    // HD surface patches cover the flat water fill. Modulate their existing
    // texture rows in horizon space without moving silhouettes or masks.
    uint32_t wave_tint(int x,int y,uint64_t frame) const {
        const float along=(ny*(x-160)-nx*(y-112))/128.f;
        const float depth=std::max(0.f,(nx*x+ny*y-haze_edge)/128.f);
        const float drift=float(frame&32767)/64.f;
        const float ripple=art->ground.sample(along*64.f/(depth+36.f)+drift*3,depth*5.f-drift*7,true);
        uint32_t tint=0xffffffff;
        if(skies.layers&LivingSkies::waves)
            tint=LivingSkies::blend(tint,0x427794,std::clamp(.19f-ripple*.012f,0.f,.45f));
        if(skies.layers&LivingSkies::reflections){
            const float path=std::max(0.f,1.f-std::abs(along-65.f+ripple*.3f)/(36.f+depth*.45f));
            tint=LivingSkies::blend(tint,0x4778ad,.21f*(1.f-path));
            tint=LivingSkies::blend(tint,skies.light==LivingSkies::sunset?0xffb065:0xf0fbff,
                path*std::clamp(.56f+ripple*.018f,0.f,1.f));
        }
        return tint&0xffffff;
    }

    uint32_t water_color(uint32_t color,unsigned i) const {
        const unsigned strength=shadow_strength[i];
        return strength && below_horizon(i)?cast_shadow(color,strength):color;
    }

    uint32_t missile_color(uint32_t base,uint32_t shadow,unsigned i) const {
        const unsigned coverage=missile_blur.empty()?0:missile_blur[i];
        return coverage>=16 || !coverage?shadow:mix(base,shadow,64+coverage*11);
    }
};
}
