#include "hwvideo/wide_scene.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void word(uint8_t* bytes,unsigned at,uint16_t value){bytes[at]=value>>8;bytes[at+1]=value;}
static void pointer(uint8_t* bytes,unsigned at,uint32_t value){word(bytes,at,value>>16);word(bytes,at+2,value);}

// Generated graphics and asset records exercise the presentation decoder;
// no arcade ROM data or executable game behavior is embedded in this fixture.
static void synthetic_assets(Roms& rom){
    rom.maincpu.init(0x40000);rom.subcpu.init(0x20000);rom.tiles.init(0xc000);
    rom.road.init(0x10000);rom.sprites.init(0x40000);
    for(unsigned frame:{0u,0x16500u,0x16550u})word(rom.subcpu.rom,frame+8,1);
    // Empty crash streams and one-frame explosion lists are enough to build
    // the asset classifier; the fixture does not animate any of them.
    for(unsigned variant=0;variant<2;++variant)pointer(rom.maincpu.rom,0xe89e + variant*4,0x1000);
    for(unsigned stream=0;stream<5;++stream)pointer(rom.maincpu.rom,0x1000+stream*4,0x1100);
    word(rom.maincpu.rom,0x1100,0xffff);
    for(unsigned phase=0;phase<2;++phase)for(unsigned pitch=0;pitch<5;++pitch)
        pointer(rom.maincpu.rom,(phase?0x2939c:0x29018)+pitch*4,0x1250);
    // A synthetic solid pen-1 text tile and an eight-row sprite. The sprite's
    // transparent end marker leaves x=6 uncovered in each row.
    for(unsigned row=0;row<8;++row){
        rom.tiles.rom[0x41*8+row]=0xff;
        const uint32_t pixels=0x111111f1;
        for(unsigned b=0;b<4;++b)rom.sprites.rom[row*4+b]=pixels>>(b*8);
    }
}

static Presentation::SceneClip clip(unsigned top,unsigned bottom,uint64_t ns){
    Presentation::SceneClip result;result.top=top;result.bottom=bottom;result.ns=ns;result.display=true;
    result.sprites[0]=0x80;
    result.text[24]=0x0241;
    result.palette[0x1c09]=0x7fff;
    return result;
}
static void sprite(Presentation::SceneClip& c,unsigned priority,bool shadow){
    const uint16_t descriptor[]{0x0100,0,0x02be,uint16_t((priority<<12)|(shadow?0x4000:0)|0x0200),0xe200,7,0,0};
    for(unsigned i=0;i<8;++i)word(c.sprites.data(),i*2,descriptor[i]);
    c.sprites[16]=0x80;
}
static void sprite_pen(Roms& rom,bool shadow){
    for(unsigned row=0;row<8;++row){const uint32_t pixels=shadow?0xaaaaaafa:0x111111f1;
        for(unsigned b=0;b<4;++b)rom.sprites.rom[row*4+b]=pixels>>(b*8);}
}

int main()try{
    {
        Presentation::AttractScoreboard scoreboard;
        std::bitset<512> art;art.set(0x20);art.set(0x30);art.set(0x89);
        scoreboard.configure(art);
        require(scoreboard.active(3) && !scoreboard.active(0x1a),"Scoreboard escaped attract mode");
        auto bg=scoreboard.collect(1,320,0,1);
        auto fg=scoreboard.collect(0,320,0,1);
        std::array<uint8_t,640> native_priority{},text{};
        std::array<uint16_t,640> sprites;sprites.fill(0xffff);
        std::array<uint32_t,16384> colors{};
        colors[0x1c00+2*8+1]=0xff123456;
        colors[0x1c00+2*8+1+8192]=0xff654321;
        require(!bg(0,0,0,0x8089,0,0,1,2) &&
            !fg(0,0,8*64+29,0x8020,0,0,0,4),"Scoreboard selected another page or detached the blank");
        for(unsigned y=0;y<2;++y)for(unsigned x=1;x<8;++x)
            require(bg(x,y,2048+6*64+32,0x8089,x,y,1,2),"Scoreboard heading remained baked");
        require(!fg(2,0,0,0x0123,2,0,1,4),"Scoreboard detached an unregistered foreground tile");
        require(fg(7,0,8*64+29,0x8030,7,0,1,4),"Scoreboard missed a scrolling placement tile");
        text[3]=4;
        native_priority[4]=2;
        sprites[4]=0x1001; // equal priority stays behind the category-1 BG
        sprites[5]=0x2001; // higher sprite covers the HD tile
        sprites[6]=0x600a; // higher shadow uses the live effects palette
        sprites[320+4]=0x1001; // the same sprite owns an originally clear pixel
        scoreboard.finish(320,0,1,native_priority,text,sprites,colors,8192);
        const auto draws=scoreboard.view();
        const auto at=[&](unsigned x,unsigned y,unsigned code)->const Presentation::ScoreboardDraw*{
            for(const auto& draw:draws)if(draw.code==code && x>=draw.x && x<draw.x+draw.width &&
                y>=draw.y && y<draw.y+draw.height)return &draw;
            return nullptr;
        };
        require(at(1,0,0x89) && at(1,0,0x89)->colors[1]==0xff123456 && !at(2,0,0x89) &&
            !at(3,0,0x89) && at(4,0,0x89) && !at(5,0,0x89) &&
            at(6,0,0x89) && at(6,0,0x89)->colors[1]==0xff654321 &&
            at(7,0,0x30) && !at(4,1,0x89) && at(5,1,0x89),
            "Scoreboard lost row palette, source layer, text or sprite priority");
    }
    auto instruments=clip(0,223,0);
    const auto set=[&](unsigned row,unsigned x,uint16_t id){instruments.text[row*64+24+x]=id|0x8600;};
    set(2,3,0x083);set(2,21,0x0d2);
    set(2,9,0x031);set(2,24,0x031);set(2,28,0x031);set(9,9,0x031);
    set(3,31,0x05b);set(5,34,0x05e);set(4,32,0x05b);
    set(25,1,0x107);set(26,2,0x1fa);set(26,3,0x1f9);set(25,25,0x1fd);set(26,25,0x1fe);
    set(25,16,0x120);set(25,17,0x120);set(25,18,0x121);
    set(25,19,0x122);set(25,20,0x123);set(24,20,0x123);
    set(25,23,0x031);set(26,29,0x010);
    std::bitset<512> gameplay_art;gameplay_art.set();
    const auto mask=[&](unsigned mode,unsigned top,unsigned bottom){
        return Presentation::gameplay_hud_cells(instruments.text,gameplay_art,mode,top,bottom);
    };
    const auto active=mask(0x10,0,223);
    require(active.count()==15 && active[2*40+9] && active[2*40+24] && active[3*40+31] &&
        active[5*40+34] && active[26*40+2] && active[26*40+25] && !active[4*40+32],
        "Gameplay HUD selected cells outside the native instruments");
    const auto stage_label=mask(0x0f,202,204);
    require(stage_label.count()==6 && stage_label[25*40+17] && stage_label[25*40+18] &&
        stage_label[25*40+19] && stage_label[25*40+20] && !active[25*40+16] &&
        !active[24*40+20] && !active[25*40+23] && !active[26*40+29],
        "Gameplay HUD did not isolate the four native STAGE label cells");
    require(mask(0x10,19,22).count()==4 && mask(0x1a,0,223).none() && mask(0x05,0,223).none(),
        "Gameplay HUD escaped the partial scanline clip or flight modes");
    set(2,3,0);set(2,21,0);
    require(mask(0x10,16,23).none(),"Gameplay HUD replaced shared digits without instrument labels");

    // Compare ownership to the native hardware predicate over every raw top
    // sprite word and tile-priority union, including category-1 text.
    for(unsigned category=0;category<2;++category)for(unsigned raw=0;raw<=0xffff;++raw){
        const auto got=Presentation::hud_occlusion(uint16_t(category<<15),uint16_t(raw));
        for(unsigned tile_priority=0;tile_priority<4;++tile_priority){
            const bool visible=raw!=0xffff && (1u<<((raw>>12)&3))>((category?8u:4u)|tile_priority);
            const unsigned expected=!visible?0:(raw&0x400f)==0x400a?1:2;
            require(got==expected,"HUD ownership disagrees with native sprite priority");
        }
    }
    Roms rom;synthetic_assets(rom);
    for(unsigned width:{320u,358u,398u}){
        Presentation::WideScene scene(rom,width);
        std::array<Presentation::SceneClip,2> clips{clip(0,3,0),clip(4,223,1)};
        clips[1].palette[0x1c09]=0x4f00;
        scene.render(clips,1,false);
        auto original=scene.view();require(original.ready,"original scene incomplete");
        require(original.hud.clips.empty()&&original.hud.occlusion.empty(),"original HUD captured unused replacement data");
        const unsigned left=(width-320)/2;
        require(original.background[left]==0xffffffff && original.background[4*width+left]==0xff0000ff,"native partial text palette changed");
        // Switching modes on the very same frame must replace the baked text.
        scene.render(clips,1,false,true,false);
        auto replaced=scene.view();require(replaced.ready,"replacement scene incomplete");
        require(replaced.background[left]==0xff000000 && replaced.background[4*width+left]==0xff000000,"original glyph remained in replacement underlay");
        require(replaced.hud.clips.size()==2&&replaced.hud.occlusion.size()==320*224,"HUD frontier extraction missing");
        require(replaced.hud.clips[0].top==0&&replaced.hud.clips[0].bottom==3&&replaced.hud.clips[1].top==4&&replaced.hud.clips[1].bottom==223,"HUD partial glyph clipping lost");
        require(replaced.hud.clips[0].entries[0]==0x0241&&replaced.hud.clips[0].colors[9]==0xffffffff&&replaced.hud.clips[1].colors[9]==0xff0000ff,"HUD text or per-frontier palette changed");
        require(replaced.hud.clips[0].colors[73]!=replaced.hud.clips[0].colors[9],"HUD effects palette missing");
        require(std::all_of(replaced.hud.occlusion.begin(),replaced.hud.occlusion.end(),[](auto p){return p==0;}),"empty sprite bank occluded HUD");
        scene.render(clips,1,false);
        require(scene.view().background[left]==0xffffffff&&scene.view().hud.clips.empty(),"same-frame original restoration failed");

        auto covered=clip(0,223,0);sprite(covered,3,false);
        scene.render(std::span(&covered,1),2,false,true,false);
        require(scene.view().hud.occlusion[0]==2&&scene.view().hud.occlusion[6]==0&&scene.view().hud.occlusion[7]==2,"native sprite coverage not retained");
        require(scene.view().sprites[left]!=0,"replacement underlay kept text priority");
        covered.text[24]|=0x8000;
        scene.render(std::span(&covered,1),3,false,true,false);
        require(scene.view().hud.occlusion[0]==0,"category-1 text occluded by priority-3 sprite");
        require(scene.view().sprites[left]!=0,"replacement underlay kept category-1 text priority");
        covered.text[24]&=0x7fff;sprite(covered,3,true);sprite_pen(rom,true);
        scene.render(std::span(&covered,1),4,false,true,false);
        require(scene.view().hud.occlusion[0]==1,"hardware HUD effects pixel lost");
        // Enhanced descriptors do not own native HUD occlusion.
        covered.sprites[0]=0x80;sprite_pen(rom,false);
        Presentation::WideDescriptor detached;
        auto source=clip(0,223,0);sprite(source,3,false);
        std::copy_n(source.sprites.begin(),16,detached.bytes.begin());detached.x=0;
        covered.extended_sprites.push_back(detached);
        scene.render(std::span(&covered,1),5,false,true,false);
        require(scene.view().hud.occlusion[0]==0,"detached sprite changed native HUD ownership");
        covered.display=false;
        scene.render(std::span(&covered,1),6,false,true,false);
        require(scene.view().hud.clips.empty()&&std::all_of(scene.view().hud.occlusion.begin(),scene.view().hud.occlusion.end(),[](auto p){return p==2;}),"disabled display exposed HUD");
        scene.reset();require(!scene.view().ready&&scene.view().hud.clips.empty()&&scene.view().hud.occlusion.empty(),"HUD data survived reset");

        std::bitset<512> arcade_art;
        arcade_art.set(0x41);
        scene.arcade_text_overlays(arcade_art);
        auto ranking=clip(0,223,0);
        ranking.mode=0x1a;
        ranking.text[2*64+24]=0x0241;
        ranking.text[24*64+24]=0x0241;
        scene.render(std::span(&ranking,1),7,false);
        const auto overlay=scene.view();
        require(overlay.hud.clips.size()==1 && overlay.hud.clips[0].arcade_overlays.count()==2 &&
            overlay.hud.clips[0].arcade_overlays[80] && overlay.hud.clips[0].arcade_overlays[24*40],
            "ranking did not select shared letter tiles in the table and initials picker");
        require(overlay.background[left]==0xffffffff && overlay.background[16*width+left]==0xff000000,
            "Arcade Overlays detached an unrelated glyph or left the ranking glyph baked in");
        ranking.mode=0x10;
        scene.render(std::span(&ranking,1),8,false);
        require(scene.view().hud.clips.empty() && scene.view().background[16*width+left]==0xffffffff,
            "Arcade Overlays replaced a shared glyph during flight");
        scene.arcade_text_overlays({});
        ranking.mode=0x1a;
        scene.render(std::span(&ranking,1),8,false);
        require(scene.view().hud.clips.empty() && scene.view().background[16*width+left]==0xffffffff,
            "Turning off Arcade Overlays did not restore ranking text");
    }
    std::cout<<"HUD scene: exhaustive native priority/effects ownership, partial text/palette clips, text-free underlay, same-frame toggles, 320/358/398 safe areas, detached isolation and reset passed.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
