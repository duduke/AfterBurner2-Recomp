#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Presentation {

struct EnvironmentTexture {
    static constexpr int width=512,height=256;
    std::array<uint8_t,width*height> values{};

    // All maps repeat horizontally. Only the ground material also tiles in
    // depth; sky and horizon art retain their near/far edges.
    float sample(float x,float y,bool repeat_depth=false) const {
        if(!repeat_depth)y=std::clamp(y,0.f,float(height-1));
        const int ix=int(std::floor(x)),iy=int(std::floor(y));
        const unsigned x0=unsigned(ix)&(width-1),x1=(x0+1)&(width-1);
        const unsigned y0=unsigned(iy)&(height-1),y1=repeat_depth?(y0+1)&(height-1):std::min(y0+1,unsigned(height-1));
        const float a=values[y0*width+x0]+(values[y0*width+x1]-values[y0*width+x0])*(x-ix);
        const float b=values[y1*width+x0]+(values[y1*width+x1]-values[y1*width+x0])*(x-ix);
        return a+(b-a)*(y-iy)-128.f;
    }
};

struct EnvironmentArt {
    EnvironmentTexture horizon,ground,sky;
    struct DistantClouds {
        EnvironmentTexture opacity,premultiplied_luma;
    };
    std::optional<DistantClouds> clouds;
};

}
