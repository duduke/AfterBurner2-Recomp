#pragma once

#include "hwvideo/hwtiles.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

namespace Presentation {

struct ScoreboardDraw {
    unsigned code,x,y,source_x,source_y,width,height;
    std::array<uint32_t,8> colors;
};

class AttractScoreboard {
public:
    bool configure(const std::bitset<512>& art) {
        if(tiles==art)return false;
        tiles=art;
        clear();
        return true;
    }
    bool active(unsigned mode)const{return mode==3 && tiles.any();}
    void clear(){draws.clear();}
    std::span<const ScoreboardDraw> view()const{return draws;}

    HWTiles::TileCollector collect(unsigned layer,unsigned width,unsigned top,unsigned bottom) {
        const size_t count=width*(bottom-top+1);
        samples[layer].assign(count,{});
        if(layer==0)foreground.assign(count,false);
        return [this,layer,width,top](int x,int y,unsigned address,uint16_t entry,
                unsigned sx,unsigned sy,uint8_t pen,uint8_t mark) {
            const unsigned i=(y-top)*width+x;
            const unsigned page=address/2048,row=address/64%32,col=address%64;
            const unsigned code=entry&0x1fff;
            // Main $018228 builds the rolling rows on page 0 and the fixed
            // banner/headers on page 1. Shared IDs elsewhere keep native art.
            const bool scoreboard=layer==0
                ?page==0 && row>=7 && row<=20 && col>=28 && col<=57
                :page==1 && ((row>=2 && row<=4 && col>=36 && col<=51) ||
                             (row==6 && col>=32 && col<=57));
            const bool selected=scoreboard && code<tiles.size() && code!=0x20 && tiles[code];
            if(selected)samples[layer][i]={entry,uint8_t(sx),uint8_t(sy),mark};
            else if(layer==0)foreground[i]=pen!=0;
            return selected;
        };
    }

    void finish(unsigned width,unsigned top,unsigned bottom,std::span<const uint8_t> priority,
            std::span<const uint8_t> text,std::span<const uint16_t> sprites,
            std::span<const uint32_t> colors,unsigned palette_size) {
        const unsigned margin=(width-320)/2;
        for(unsigned layer:{1u,0u}) {
            std::vector<size_t> retained(width,no_draw),row_draws(width,no_draw);
            for(unsigned y=top;y<=bottom;++y){
                const auto status=[&](unsigned x,const Sample& at){
                    if(!at.mark || (layer==1 && foreground[(y-top)*width+x]))return 2u;
                    if(x>=margin && x<margin+320 && text[y*320+x-margin])return 2u;
                    const unsigned i=y*width+x,word=sprites[i];
                    // The retained native priority applies even at the edge
                    // of a glyph, where an opaque sprite may own the pixel.
                    if(word==0xffff || (1u<<((word>>12)&3))<=priority[i])return 0u;
                    return (word&0x400f)==0x400a?1u:2u;
                };
                for(unsigned x=0;x<width;){
                    const auto& sample=samples[layer][(y-top)*width+x];
                    const unsigned effect=status(x,sample);
                    if(effect==2){++x;continue;}
                    unsigned end=x+1;
                    for(;end<width && sample.x+end-x<8;++end){
                        const auto& next=samples[layer][(y-top)*width+end];
                        if(next.entry!=sample.entry || next.x!=sample.x+end-x ||
                           next.y!=sample.y || status(end,next)!=effect)break;
                    }
                    ScoreboardDraw rect{unsigned(sample.entry&0x1fff),x,y,sample.x,sample.y,end-x,1,{}};
                    const auto bank=(sample.entry>>6)&0x7f;
                    std::copy_n(colors.begin()+0x1c00+8*bank+effect*palette_size,8,rect.colors.begin());
                    auto index=retained[x];
                    if(index!=no_draw && extends(draws[index],rect))++draws[index].height;
                    else {index=draws.size();draws.push_back(rect);}
                    row_draws[x]=index;
                    x=end;
                }
                retained.swap(row_draws);
                std::fill(row_draws.begin(),row_draws.end(),no_draw);
            }
        }
    }

private:
    struct Sample {uint16_t entry{};uint8_t x{},y{},mark{};};
    static constexpr size_t no_draw=size_t(-1);
    static bool extends(const ScoreboardDraw& old,const ScoreboardDraw& next){
        return old.code==next.code && old.width==next.width && old.source_x==next.source_x &&
            old.source_y+old.height==next.source_y && old.y+old.height==next.y && old.colors==next.colors;
    }
    std::bitset<512> tiles;
    std::array<std::vector<Sample>,2> samples;
    std::vector<uint8_t> foreground;
    std::vector<ScoreboardDraw> draws;
};

}
