#pragma once

#include "engine/custom_stage_assets.hpp"
#include <algorithm>
#include <cmath>
#include <span>

namespace Frontend {

// Angles belong to the illustrated cel. Subtract them from the continuous
// world rotation so switching views doesn't apply the bank twice.
struct StagePose {
    const CustomStage::DecodedImage* image{};
    bool mirror{};
    double bank{};

    static StagePose select(const CustomStage::StagePackage& pack, const std::string& base,
                            const std::string& suffix, bool mirror=false, double bank=0) {
        if (base.empty()) return {};
        if (!suffix.empty())
            if (auto cel=pack.image(pack.pose_path(base,suffix)))
                return {cel.get(),mirror,mirror ? -bank : bank};
        return {pack.image(base).get()};
    }
    static StagePose fighter(const CustomStage::StagePackage& pack, double y, double angle) {
        // The camera looks down on low aircraft and up at high ones.
        const int pitch=y>110 ? 0 : y<64 ? 2 : 1;
        const bool banking=std::abs(angle)>.13;
        return select(pack,pack.definition.conditions.fighter_art,
            banking ? std::to_string(pitch)+"-bank" : pitch==1 ? "" : std::to_string(pitch),
            angle<0, .17);
    }
    static StagePose ship(const CustomStage::StagePackage& pack, double x) {
        return select(pack,pack.definition.conditions.ship_art,x<124 ? "1" : x>196 ? "2" : "");
    }
    static StagePose parked(const CustomStage::StagePackage& pack, double offset, bool flip) {
        const auto& jet=pack.definition.carrier_art->jet;
        if (std::abs(offset)>.10)
            if (auto side=pack.image(pack.pose_path(jet,"1"))) return {side.get(),offset>0};
        return {pack.image(jet).get(),flip};
    }
    static StagePose hull(const CustomStage::StagePackage& pack, double angle) {
        const double a=std::abs(angle);
        return select(pack,pack.definition.boss->hull_asset,a>.19 ? "2" : a>.065 ? "1" : "",
                      angle<0,a>.19 ? .10 : .02);
    }
};

// The same painter targets either the native background or a transparent
// premultiplied layer at presentation resolution. Coordinates stay in board pixels.
struct StageCanvas {
    std::span<uint32_t> pixels;
    int width, height;
    int scale=1;

    static void blend(uint32_t& dst,unsigned r,unsigned g,unsigned b,unsigned a) {
        a=std::min(255u,a);
        const auto channel=[&](unsigned c,unsigned shift){
            return (c*a+((dst>>shift)&255)*(255-a))/255;
        };
        dst=(channel(255,24)<<24)|(channel(r,16)<<16)|(channel(g,8)<<8)|channel(b,0);
    }
    template<class Paint>
    void area(double cx,double cy,double rx,double ry,Paint paint) const {
        const int left=std::max(0,int((cx-rx)*scale)),right=std::min(width,int((cx+rx)*scale)+1);
        const int top=std::max(0,int((cy-ry)*scale)),bottom=std::min(height,int((cy+ry)*scale)+1);
        for(int y=top;y<bottom;++y)for(int x=left;x<right;++x)
            paint(pixels[size_t(y)*width+x],(x+.5)/scale-cx,(y+.5)/scale-cy);
    }
    void sprite(StagePose pose,double cx,double cy,double w,double h,double angle,
                double opacity=1,double flash=0,double night=0) const {
        if(!pose.image || w<1 || h<1 || opacity<=0)return;
        const auto& image=*pose.image;
        const double c=std::cos(angle-pose.bank),s=std::sin(angle-pose.bank);
        const double dim=std::clamp(1-.75*night,.2,1.);
        const unsigned lit=unsigned(std::clamp(flash,0.,1.)*150);
        const double rx=(std::abs(w*c)+std::abs(h*s))/2;
        const double ry=(std::abs(w*s)+std::abs(h*c))/2;
        area(cx,cy,rx,ry,[&](uint32_t& dst,double x,double y){
            const double u=(x*c+y*s)/w+.5,v=(-x*s+y*c)/h+.5;
            if(u<0 || u>=1 || v<0 || v>=1)return;
            unsigned col=unsigned(u*image.width);
            if(pose.mirror)col=image.width-1-col;
            const auto* p=&image.rgba[4*(size_t(v*image.height)*image.width+col)];
            if(!p[3])return;
            const auto color=[&](unsigned value){
                const unsigned base=unsigned(value*dim);
                return base+(255-base)*lit/255;
            };
            blend(dst,color(p[0]),color(p[1]),color(p[2]),unsigned(p[3]*opacity));
        });
    }
    void disk(double x,double y,double radius,unsigned r,unsigned g,unsigned b,double alpha) const {
        if(radius<=0 || alpha<=0)return;
        area(x,y,radius,radius,[&](uint32_t& dst,double dx,double dy){
            const double q=(dx*dx+dy*dy)/(radius*radius);
            if(q<=1)blend(dst,r,g,b,unsigned(255*alpha*(q>.6 ? 1-q : 1.)));
        });
    }
};
}
