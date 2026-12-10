#pragma once

#include <SDL3/SDL.h>
#include <memory>
#include "hwvideo/environment_art.hpp"

namespace Frontend {

inline std::unique_ptr<Presentation::EnvironmentArt> load_environment_art() {
#if SDL_VERSION_ATLEAST(3,4,0)
    auto art=std::make_unique<Presentation::EnvironmentArt>();
    const auto load=[](const char* path,Presentation::EnvironmentTexture& target,
            Presentation::EnvironmentTexture* opacity=nullptr) {
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> png(SDL_LoadPNG(path),SDL_DestroySurface);
        if(!png || png->w!=target.width || png->h!=target.height)return false;
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> rgba(
            SDL_ConvertSurface(png.get(),SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
        if(!rgba)return false;
        for(int y=0;y<target.height;++y){
            const auto* row=static_cast<const uint8_t*>(rgba->pixels)+y*rgba->pitch;
            for(int x=0;x<target.width;++x){
                const auto* pixel=row+x*4;
                const auto i=y*target.width+x;
                if(opacity){
                    const unsigned luma=(54u*pixel[0]+183u*pixel[1]+19u*pixel[2]+128)/256;
                    opacity->values[i]=pixel[3];
                    target.values[i]=uint8_t((luma*pixel[3]+127)/255);
                }else{
                    if(pixel[3]!=255 || pixel[0]!=pixel[1] || pixel[1]!=pixel[2])return false;
                    target.values[i]=pixel[0];
                }
            }
        }
        return true;
    };
    if(load("assets/scenery/environment-v1/art/horizon.png",art->horizon) &&
       load("assets/scenery/environment-v1/art/road.png",art->ground) &&
       load("assets/scenery/environment-v1/art/sky.png",art->sky)){
        auto& clouds=art->clouds.emplace();
        if(!load("assets/scenery/environment-v1/art/distant-clouds.png",
                clouds.premultiplied_luma,&clouds.opacity))art->clouds.reset();
        return art;
    }
#endif
    return {};
}

}
