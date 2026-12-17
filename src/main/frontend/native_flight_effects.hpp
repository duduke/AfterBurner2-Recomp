#pragma once
#include "frontend/native_flight_motion.hpp"

namespace Frontend {

// Samples completed presentation lists only. All distances are in native
// screen pixels, all lifetimes in board frames, independent of display rate.
class FlightEffects {
    enum Layer : unsigned { heat=1, smoke=2, vapor=4, light=8, vibration=16 };
    using Point=Presentation::ExhaustPoint;
    struct Puff {float x,y,size; unsigned age;};
    std::vector<Puff> trails,lights;
    std::vector<uint32_t> distortion;
    std::vector<SDL_Vertex> vertices;
    std::array<Point,2> engines{},wings{};
    uint64_t frame=UINT64_MAX;
    unsigned mask{};
    Presentation::CameraPose prior{};
    float plume{},bank{},shock{},previous_shock{},energy{};

    static bool visible(const Presentation::PlayerAircraftScene& scene,const Presentation::PlayerAircraftDraw& d){
        const size_t length=d.mask_width?d.mask_width*(d.bottom-d.top+1):320*224;
        auto pixels=scene.visibility.subspan(d.mask_offset,length);
        return std::any_of(pixels.begin(),pixels.end(),[](uint8_t v){return v!=0;});
    }
    static void add(std::vector<Puff>& points,Puff p,size_t limit){
        // Several clips may draw the same cel. Also bound overdraw from
        // clustered trails, where a single sprite covers adjacent samples.
        for(auto i=points.rbegin();i!=points.rend() && !i->age;++i)
            if(std::abs(i->x-p.x)<3 && std::abs(i->y-p.y)<3)return;
        if(points.size()<limit)points.push_back(p);
    }
    void disc(float x,float y,float w,float h,SDL_FColor color){
        constexpr int sides=16;
        static const auto ring=[]{
            std::array<SDL_FPoint,sides> r{};
            for(int i=0;i<sides;++i){
                const float angle=i*(2*std::numbers::pi_v<float>/sides);
                r[i]={std::cos(angle),std::sin(angle)};
            }
            return r;
        }();
        const SDL_Vertex center{{x,y},color,{}};
        color.a=0;
        for(int i=0;i<sides;++i){
            vertices.push_back(center);
            for(auto j:{i,(i+1)%sides})
                vertices.push_back({{x+w*ring[j].x,y+h*ring[j].y},color,{}});
        }
    }
public:
    void reset(){
        frame=UINT64_MAX;mask=0;trails.clear();lights.clear();
        shock=previous_shock=energy=plume=bank=0;
    }
    template<class Lookup>
    void publish(uint64_t number,unsigned flags,const Presentation::CameraPose& camera,
                 Presentation::PlayerAircraftScene player,Presentation::PlayerAircraftScene below,
                 Presentation::PlayerAircraftScene above,Lookup lookup){
        if(!flags || camera.mode!=0x10){reset();return;}
        if(mask!=flags || prior.stage!=camera.stage || number<frame || number-frame>1)reset();
        if(frame==number)return;
        frame=number;mask=flags;
        plume=bank=0;
        if(mask&(heat|vapor))for(const auto& d:player.draws){
            if(d.player_damage || !visible(player,d))continue;
            const auto pair=lookup(d);
            if(!pair)continue;
            engines={(*pair)[0].art,(*pair)[1].art};
            const float dx=engines[1].x-engines[0].x,dy=engines[1].y-engines[0].y;
            const float span=std::hypot(dx,dy);
            if(span<4)continue;
            if(mask&heat)plume=std::min(span,24.f)*(d.boosting?1.65f:.85f);
            if(mask&vapor){
                bank=std::clamp((std::abs(dy)/span-.18f)*2.3f,0.f,1.f);
                // Follow the mirrored engine axis outboard, then forward
                // towards the wing leading edge, even in a near vertical roll.
                for(int i=0;i<2;++i){
                    const float side=i?1.32f:-1.32f;
                    const float forward=dx<0?-.52f:.52f;
                    wings[i]={engines[i].x+side*dx+forward*dy,engines[i].y+side*dy-forward*dx};
                }
            }
            break;
        }
        // Carry old puffs through the board camera change before applying
        // the fractional display transform. Discard them across camera cuts.
        if(!trails.empty()){
            const int dx=camera.x-prior.x,dy=camera.y-prior.y;
            const int roll=((int(camera.roll)-int(prior.roll)+128)&255)-128;
            if(std::abs(dx)>24 || std::abs(dy)>24 || std::abs(roll)>16)trails.clear();
            const CameraTransform shift(320,prior,{float(dx),float(dy),-roll*(360.f/256)});
            for(auto& p:trails){
                const auto pos=shift.project(p.x,p.y);
                ++p.age;p.x=pos.x;p.y=pos.y-.24f;
            }
        }
        prior=camera;
        std::erase_if(trails,[](const Puff& p){return p.age>=32;});
        lights.clear();
        float peak=0;
        for(auto scene:{below,above})for(const auto& d:scene.draws){
            if(!(d.smoke && (mask&smoke)) && !(d.blast && (mask&(light|vibration))))continue;
            if(!visible(scene,d))continue;
            const Puff p{d.x+d.width*.5f,d.y+d.height*.5f,std::sqrt(float(d.width)*d.height),0};
            if(d.smoke){
                if(frame%2==0)add(trails,p,128);
            }else{
                if(mask&light)add(lights,p,10);
                peak=std::max(peak,std::min(1.f,p.size/80));
            }
        }
        previous_shock=shock;
        shock=std::max(.79f*shock,peak-energy);
        energy=peak;
    }
    void vibrate(Presentation::FlightMotion& motion)const{
        if(!(mask&vibration) || std::max(shock,previous_shock)<.01f)return;
        const float t=float(frame%64)-motion.remaining;
        const float a=std::lerp(shock,previous_shock,motion.remaining);
        motion.camera_x+=.42f*a*std::sin(t*(2*std::numbers::pi_v<float>*13/64));
        motion.camera_y+=.58f*a*std::cos(t*(2*std::numbers::pi_v<float>*17/64));
    }
    std::span<const uint32_t> refract(std::span<const uint32_t> src,int width){
        if(!plume)return src;
        distortion.assign(src.begin(),src.end());
        for(auto p:engines){
            p.x+=(width-320)*.5f;
            for(int y=std::max(0,int(p.y));y<224 && y<p.y+plume;++y){
                const float t=std::clamp((y-p.y)/plume,0.f,1.f);
                const float radius=plume*(.18f+.19f*t);
                const float wave=std::sin(y*.79f-float(frame%32)*(.25f*std::numbers::pi_v<float>))*4*t*(1-t);
                for(int x=std::max(1,int(p.x-radius)+1);x<width-1 && x<p.x+radius;++x){
                    const float u=(x-p.x)/radius;
                    const unsigned f=unsigned(224*std::abs(wave)*std::max(0.f,1-u*u));
                    const int i=y*width+x;
                    const uint32_t a=src[i],b=src[i+(wave>0?1:-1)];
                    const auto blend=[&](unsigned m){return (((a&m)*(256-f)+(b&m)*f)>>8)&m;};
                    distortion[i]=(a&0xff000000)|blend(0xff00ff)|blend(0xff00);
                }
            }
        }
        return distortion;
    }
    void draw(SDL_Renderer* renderer,unsigned width,const Presentation::CameraPose& camera,
              const Presentation::FlightMotion& motion){
        if(trails.empty() && lights.empty() && !bank)return;
        const CameraTransform transform(width,camera,motion);
        const float origin=(width-320)*.5f;
        vertices.clear();
        for(auto p:trails){
            const float t=std::max(0.f,p.age-motion.remaining)/32;
            const auto pos=transform.project(origin+p.x,p.y+.24f*motion.remaining);
            const float r=std::clamp(p.size*.5f,2.f,7.f)+t*5;
            disc(pos.x,pos.y,r,r*1.15f,{.86f,.89f,.94f,.26f*(1-t)*(1-t)});
        }
        if(bank)for(auto p:wings){
            for(int i=0;i<12;++i){
                const float t=i/12.f;
                disc(origin+p.x+motion.aircraft_x,p.y+motion.aircraft_y+t*(14+bank*14),
                     1.8f+t*2.8f,5,{.88f,.96f,1,.32f*bank*(1-t)});
            }
        }
        for(auto p:lights){
            const auto pos=transform.project(origin+p.x,p.y);
            const float r=std::min(92.f,p.size*1.42f);
            disc(pos.x,pos.y,r,r*.87f,{1,.42f,.08f,.38f});
            disc(pos.x,pos.y,r*.7f,r*.65f,{1,.81f,.43f,.48f});
        }
        SDL_BlendMode old{};
        if(!SDL_GetRenderDrawBlendMode(renderer,&old))throw std::runtime_error(SDL_GetError());
        const bool ok=SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND) &&
            SDL_RenderGeometry(renderer,nullptr,vertices.data(),int(vertices.size()),nullptr,0);
        if(!SDL_SetRenderDrawBlendMode(renderer,old) || !ok)throw std::runtime_error(SDL_GetError());
    }
};

}
