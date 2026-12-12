#pragma once

#include <SDL3/SDL.h>
#include <cstdio>
#include <filesystem>
#include <memory>
#include "hwvideo/environment_art.hpp"
#include "hwvideo/shadow_art.hpp"
#include "roms.hpp"

namespace Frontend {

inline std::unique_ptr<Presentation::ShadowArt> load_shadow_art(const Roms& rom,
        const std::filesystem::path& directory="assets/scenery/cast-shadows-v1/art") {
#if SDL_VERSION_ATLEAST(3,4,0)
    auto art=std::make_unique<Presentation::ShadowArt>();
    using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
    const auto word=[&](unsigned at){return uint16_t(rom.subcpu.rom[at]<<8|rom.subcpu.rom[at+1]);};
    for(unsigned i=0;i<art->masks.size();++i){
        const unsigned frame=art->families[i/art->lods].root+16*(i%art->lods);
        if(!rom.subcpu.rom || frame+16>rom.subcpu.length)return {};
        auto& mask=art->masks[i];
        mask.width=word(frame);mask.height=unsigned(word(frame+2))+1;
        mask.bank=word(frame+4)>>9;mask.offset=word(frame+6);mask.pitch=word(frame+8);
        if(!mask.width || mask.width>1024 || mask.height>1024 || !mask.pitch || mask.width>mask.pitch*8)return {};
        char name[32];
        std::snprintf(name,sizeof(name),"sub_%06x.png",frame);
        const auto path=(directory/name).generic_string();
        Surface image(SDL_LoadPNG(path.c_str()),SDL_DestroySurface);
        if(!image)if(const auto* base=SDL_GetBasePath())
            image.reset(SDL_LoadPNG((std::filesystem::path(base)/path).string().c_str()));
        constexpr unsigned scale=Presentation::ShadowMask::scale;
        const unsigned width=mask.width*scale,height=mask.height*scale;
        if(!image || unsigned(image->w)!=width || unsigned(image->h)!=height)return {};
        Surface rgba(SDL_ConvertSurface(image.get(),SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
        if(!rgba)return {};
        mask.alpha.resize(width*height);
        for(unsigned y=0;y<height;++y){
            const auto* row=static_cast<const uint8_t*>(rgba->pixels)+y*rgba->pitch;
            for(unsigned x=0;x<width;++x){
                const auto* pixel=row+x*4;
                if(pixel[0] || pixel[1] || pixel[2])return {};
                mask.alpha[y*width+x]=pixel[3];
            }
        }
        if(std::none_of(mask.alpha.begin(),mask.alpha.end(),[](uint8_t value){return value!=0;}))return {};
        mask.average.resize(mask.width*mask.height);
        for(unsigned y=0;y<mask.height;++y)for(unsigned x=0;x<mask.width;++x){
            unsigned total=0;
            for(unsigned sy=0;sy<scale;++sy)for(unsigned sx=0;sx<scale;++sx)
                total+=mask.alpha[(y*scale+sy)*width+x*scale+sx];
            mask.average[y*mask.width+x]=(total+scale*scale/2)/(scale*scale);
        }
    }
    return art;
#else
    (void)rom;
    return {};
#endif
}

inline std::unique_ptr<Presentation::EnvironmentArt> load_environment_art(
        const std::filesystem::path& directory="assets/scenery/environment-v1/art") {
#if SDL_VERSION_ATLEAST(3,4,0)
    auto art=std::make_unique<Presentation::EnvironmentArt>();
    const auto load=[&](const char* name,Presentation::EnvironmentTexture& target,
            Presentation::EnvironmentTexture* opacity=nullptr) {
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> png(SDL_LoadPNG((directory/name).generic_string().c_str()),SDL_DestroySurface);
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
    if(load("horizon.png",art->horizon) &&
       load("road.png",art->ground) &&
       load("sky.png",art->sky)){
        auto& clouds=art->clouds.emplace();
        if(!load("distant-clouds.png",
                clouds.premultiplied_luma,&clouds.opacity))art->clouds.reset();
        return art;
    }
#endif
    return {};
}

}
