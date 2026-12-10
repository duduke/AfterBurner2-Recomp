#pragma once

#include <SDL3/SDL.h>
#include <array>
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
        if(!texture){
            texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,224));
            if(!texture || !SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND) ||
                !SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_NEAREST))throw std::runtime_error(SDL_GetError());
        }
        if(!uploaded || last_frame!=frame){
            if(!SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),320*4))throw std::runtime_error(SDL_GetError());
            last_frame=frame;uploaded=true;
        }
        const SDL_FRect destination{(width-320)*.5f+motion.aircraft_x,motion.aircraft_y,320,224};
        if(!SDL_RenderTexture(renderer,texture.get(),nullptr,&destination))throw std::runtime_error(SDL_GetError());
    }
private:
    struct Delete {void operator()(SDL_Texture* value)const{SDL_DestroyTexture(value);}};
    std::unique_ptr<SDL_Texture,Delete> texture;
    uint64_t last_frame{};
    bool uploaded{};
};

}
