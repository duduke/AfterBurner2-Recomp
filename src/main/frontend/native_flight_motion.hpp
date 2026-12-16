#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <unordered_map>
#include "hwvideo/player_aircraft.hpp"
#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include "hwvideo/flight_motion.hpp"

namespace Frontend {

class CameraTransform {
    float cx,cy,dx,dy,cosine,sine;
public:
    CameraTransform(unsigned width,const Presentation::CameraPose& camera,
            const Presentation::FlightMotion& motion):
        cx(width*.5f+camera.x),cy(112.f+camera.y),dx(motion.camera_x),dy(motion.camera_y),
        cosine(std::cos(motion.camera_angle*(std::numbers::pi_v<float>/180))),
        sine(std::sin(motion.camera_angle*(std::numbers::pi_v<float>/180))) {}
    SDL_FPoint project(float x,float y)const{
        const float px=x-cx,py=y-cy;
        return {cx+dx+px*cosine-py*sine,cy+dy+px*sine+py*cosine};
    }
};


// Follow completed screen-space centers, including the part of their
// travel already supplied by the camera. Never interpolate the cel itself.
class SpriteMotion {
    struct Center {float x,y;bool ambiguous{};};
    std::unordered_map<uint64_t,Center> prior,latest;
    uint64_t number=UINT64_MAX;
    float remaining{};
    static Center center(const Presentation::PlayerAircraftDraw& d){
        return {d.x+d.width*.5f,d.y+d.height*.5f};
    }
public:
    void reset(){prior.clear();latest.clear();number=UINT64_MAX;remaining=0;}
    void publish(uint64_t frame,float fraction,const Presentation::PlayerAircraftScene& below,
                 const Presentation::PlayerAircraftScene& above){
        remaining=fraction;
        if(frame==number)return;
        prior.swap(latest);latest.clear();
        if(number==UINT64_MAX || frame!=number+1)prior.clear();
        number=frame;
        for(auto scene:{below,above})for(const auto& d:scene.draws){
            if(!d.motion_key || d.screen_space)continue;
            auto c=center(d);
            auto [it,added]=latest.try_emplace(d.motion_key,c);
            // Repeated raster clips can refer to the same descriptor.
            if(!added && (it->second.x!=c.x || it->second.y!=c.y))it->second.ambiguous=true;
        }
    }
    SDL_FPoint offset(const Presentation::PlayerAircraftDraw& d,float origin,const CameraTransform* camera)const{
        if(!remaining || !d.motion_key || d.screen_space)return {};
        const auto a=prior.find(d.motion_key),b=latest.find(d.motion_key);
        if(a==prior.end() || b==latest.end() || a->second.ambiguous || b->second.ambiguous)return {};
        const auto from=a->second,to=b->second;
        const float x=from.x-to.x,y=from.y-to.y;
        if(std::abs(x)>48 || std::abs(y)>40)return {};
        const SDL_FPoint now{origin+to.x,to.y};
        const auto projected=camera?camera->project(now.x,now.y):now;
        return {now.x-projected.x+x*remaining,now.y-projected.y+y*remaining};
    }
};

// Reproject the completed world plane around the observed arcade camera.
// Clamped edge strips cover the exposed margins without changing the scale.
inline bool draw_camera(SDL_Renderer* renderer,SDL_Texture* texture,unsigned width,
        const Presentation::CameraPose& camera,const Presentation::FlightMotion& motion){
    if(!motion.camera_moving())return SDL_RenderTexture(renderer,texture,nullptr,nullptr);
    constexpr float height=224,edge=320;
    const std::array<float,4> columns{-edge,0,float(width),width+edge},rows{-edge,0,height,height+edge};
    constexpr std::array<float,4> uv{0,0,1,1};
    const CameraTransform transform(width,camera,motion);
    std::array<SDL_Vertex,16> vertices{};
    for(unsigned y=0;y<4;++y)for(unsigned x=0;x<4;++x)
        vertices[y*4+x]={transform.project(columns[x],rows[y]),{1,1,1,1},{uv[x],uv[y]}};
    std::array<int,54> indices{};
    unsigned out=0;
    for(int y=0;y<3;++y)for(int x=0;x<3;++x){
        const int i=y*4+x;
        for(const int vertex:{i,i+1,i+4,i+1,i+5,i+4})indices[out++]=vertex;
    }
    return SDL_RenderGeometry(renderer,texture,vertices.data(),vertices.size(),indices.data(),indices.size());
}

class OriginalAircraftLayer {
public:
    void reset(){uploaded=false;}
    void release(){texture.reset();reset();}

    void draw(SDL_Renderer* renderer,std::span<const uint32_t> pixels,unsigned width,uint64_t frame,
            const Presentation::FlightMotion& motion){
        if(pixels.empty())return;
        upload(renderer,pixels,320,frame,SDL_BLENDMODE_BLEND);
        const SDL_FRect destination{(width-320)*.5f+motion.aircraft_x,motion.aircraft_y,320,224};
        if(!SDL_RenderTexture(renderer,texture.get(),nullptr,&destination))throw std::runtime_error(SDL_GetError());
    }
    void draw_effects(SDL_Renderer* renderer,std::span<const uint32_t> pixels,unsigned width,uint64_t frame,
            const Presentation::CameraPose& camera,const Presentation::FlightMotion& motion){
        if(pixels.empty())return;
        upload(renderer,pixels,width,frame,SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        if(!draw_camera(renderer,texture.get(),width,camera,motion))throw std::runtime_error(SDL_GetError());
    }
private:
    void upload(SDL_Renderer* renderer,std::span<const uint32_t> pixels,unsigned width,uint64_t frame,SDL_BlendMode blend){
        if(!texture || texture_width!=width || texture_blend!=blend){
            texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,width,224));
            if(!texture || !SDL_SetTextureBlendMode(texture.get(),blend) ||
               !SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_NEAREST))throw std::runtime_error(SDL_GetError());
            texture_width=width;texture_blend=blend;uploaded=false;
        }
        if(!uploaded || last_frame!=frame){
            if(!SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),width*4))throw std::runtime_error(SDL_GetError());
            last_frame=frame;uploaded=true;
        }
    }
    struct Delete {void operator()(SDL_Texture* value)const{SDL_DestroyTexture(value);}};
    std::unique_ptr<SDL_Texture,Delete> texture;
    uint64_t last_frame{};
    unsigned texture_width{};
    SDL_BlendMode texture_blend{};
    bool uploaded{};
};

}
