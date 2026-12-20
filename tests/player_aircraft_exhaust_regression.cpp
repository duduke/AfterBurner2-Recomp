#include "frontend/native_player_aircraft.hpp"
#include "frontend/native_settings.hpp"
#include "hwvideo/aircraft_exhaust.hpp"
#include "hwvideo/wide_scene.hpp"
#include "roms.hpp"
#include <iostream>
#include <limits>
#include <set>

namespace {
using namespace Presentation;
void require(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
unsigned word(const uint8_t* rom,unsigned address){return unsigned(rom[address])<<8|rom[address+1];}
unsigned pointer(const uint8_t* rom,unsigned address){return ((word(rom,address)<<16)|word(rom,address+2))&0xffffff;}

using Sprite=std::array<uint8_t,16>;
void write(Sprite& sprite,unsigned index,uint16_t value){sprite[index*2]=value>>8;sprite[index*2+1]=value;}
uint16_t read(const Sprite& sprite,unsigned index){return word(sprite.data(),index*2);}
Sprite descriptor(const uint8_t* sub,unsigned frame,bool mirror,unsigned palette){
    const auto pitch=word(sub,frame+8);
    const std::array<uint16_t,8> words{uint16_t((256+72)|word(sub,frame+4)),
        uint16_t(word(sub,frame+6)+(mirror?pitch-1:0)),uint16_t(190+100+(pitch<<9)),0x3200,
        uint16_t(0xa200|(mirror?0:0x4000)),uint16_t(word(sub,frame+2)),uint16_t(palette),0};
    Sprite sprite{};
    for(unsigned i=0;i<words.size();++i)write(sprite,i,words[i]);
    return sprite;
}

using Pixel=std::pair<int,int>;
std::set<Pixel> raster(const Sprite& sprite,std::span<const uint8_t> rom,const EffectAssets& effects,
        SpriteShift shift={}){
    std::set<Pixel> pixels;
    decode(sprite,rom,0,223,effects,[&](int x,unsigned y,uint16_t,Effect){pixels.emplace(x,y);},
           0,319,{},std::span(&shift,1));
    return pixels;
}

void place(Sprite& sprite,const std::set<Pixel>& pixels,ExhaustPoint anchor){
    require(!pixels.empty(),"ROM flame fixture is empty");
    int x0=319,x1=0,y0=223,y1=0;
    for(auto [x,y]:pixels){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
    const int x=std::lround(anchor.x-(x0+x1+1)*.5f),y=std::lround(anchor.y-(y0+y1+1)*.5f);
    write(sprite,0,(read(sprite,0)&~511)|((read(sprite,0)+y)&511));
    write(sprite,2,(read(sprite,2)&~511)|((read(sprite,2)+x)&511));
}
}

int main(int argc,char** argv)try{
    require(argc==2,"Expected Antigravity pack path");
    require(SDL_Init(SDL_INIT_VIDEO),SDL_GetError());
    auto surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(320,224,SDL_PIXELFORMAT_ARGB8888),SDL_DestroySurface);
    auto renderer=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>(
        SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    require(bool(renderer),SDL_GetError());
    Frontend::NativePlayerAircraft aircraft(renderer.get());
    if(!aircraft.load(argv[1]))throw std::runtime_error(aircraft.load_error());
    require(aircraft.supported_roots().size()==22,"Expected all 22 flight roots");
    Roms rom;require(rom.load_aburner2(),"ROMs required");
    const auto main=std::span(rom.maincpu.rom,rom.maincpu.length),sub=std::span(rom.subcpu.rom,rom.subcpu.length);
    const auto sprites=std::span(rom.sprites.rom,rom.sprites.length);
    const PlayerAircraftAssets catalog(main,sub);
    const EffectAssets effects(main,sub);
    const EnemyAircraftAssets scene_catalog(main,sub);
    Frontend::NativePlayerAircraft flames(renderer.get());
    std::vector<std::filesystem::path> manifests;
    for(const auto* path:Frontend::hd_afterburner_manifests)manifests.emplace_back(path);
    if(!flames.load_packs(manifests,&scene_catalog))throw std::runtime_error(flames.load_error());
    require(flames.supported_art().size()==90,"Expected all 90 afterburner frame registrations");
    std::set<unsigned> all_flames;
    auto hd=std::make_unique<WideScene>(rom,398);
    hd->enemy_aircraft(flames.supported_art());
    hd->aircraft_exhaust([&](const auto& draw){return aircraft.exhaust(draw);});
    hd->flight_motion(true);
    hd->player_aircraft(true,1u<<unsigned(Effect::afterburner),aircraft.supported_roots());
    auto wide=std::make_unique<WideScene>(rom,398);
    wide->player_aircraft(true,0,aircraft.supported_roots());
    wide->aircraft_exhaust([&](const auto& draw){return aircraft.exhaust(draw);});
    wide->flight_motion(true);
    SceneClip clip;clip.bottom=223;clip.display=true;clip.mode=0x10;clip.throttle=0xff;
    std::fill_n(clip.palette.begin()+0x801,14,0x7fff);
    std::set<int> lods;
    for(unsigned i=0;i<64;++i)lods.insert(int16_t(word(sub.data(),0x9e8+i*8)));
    require(lods.size()==5,"Expected five hardware LODs");
    unsigned pairs=0,mirrored=0,hd_frame=0,singles=0;
    const auto match=[&](unsigned frame,bool mirror){
        const auto sprite=descriptor(sub.data(),frame,mirror,0xf2);
        std::array<uint16_t,8> words;for(unsigned i=0;i<8;++i)words[i]=read(sprite,i);
        return catalog.match(words,0,223,INT32_MIN,aircraft.supported_roots());
    };
    for(unsigned pitch=0;pitch<5;++pitch)for(int bank=-5;bank<=5;++bank)for(int lod:lods){
        const unsigned root=pointer(main.data(),pointer(main.data(),0x28c94+pitch*4)+bank*16);
        const auto draw=match(root+lod,bank<0),unflipped=match(root+lod,false);
        require(draw && unflipped && draw->root_frame_address==root,"Aircraft LOD did not resolve");
        const auto nozzles=aircraft.exhaust(*draw),reference=aircraft.exhaust(*unflipped);
        require(nozzles && reference,"Aircraft LOD has no exhaust registration");
        const auto pose=aircraft.flight_anchors(*draw),base=aircraft.flight_anchors(*unflipped);
        require(pose && base && pose->forward && base->forward,"Missing forward registration");
        const auto reflected=[&](ExhaustPoint p,ExhaustPoint ref){
            const float x=ref.x-unflipped->x;
            return std::abs(p.x-draw->x-(bank<0?draw->width-x:x))<.001f && std::abs(p.y-ref.y)<.001f;
        };
        require(reflected(*pose->forward,*base->forward),"Forward point failed to mirror");
        for(unsigned side=0;side<2;++side)
            require(pose->wings[side] && base->wings[side] && reflected(*pose->wings[side],*base->wings[side]),
                "Wing registration missing or reversed at active LOD");
        for(unsigned side=0;side<2;++side){
            const auto n=(*nozzles)[side],ref=(*reference)[side];
            const float expected=bank<0?draw->width-(ref.art.x-unflipped->x):ref.art.x-unflipped->x;
            require(std::abs(n.art.x-draw->x-expected)<.001f && std::abs(n.art.y-ref.art.y)<.001f,
                    "Nozzle did not mirror with the registered aircraft");
        }
        for(unsigned phase=0;phase<2;++phase){
            const unsigned entry=pointer(main.data(),(phase?0x2939c:0x29018)+pitch*4)+bank*16;
            std::array<Sprite,2> flame;
            for(unsigned side=0;side<2;++side){
                // Recreate this pair's actual ROM art near the nozzle. The
                // deliberately reversed slot order exercises association.
                auto& shape=flame[side^1];
                shape=descriptor(sub.data(),pointer(main.data(),entry+side*4)+lod,side?bank<=0:bank<0,0x80);
                place(shape,raster(shape,sprites,effects),(*nozzles)[side].native);
            }
            std::array<uint8_t,48> bank_bytes{};bank_bytes[32]=0x80;
            for(unsigned i=0;i<2;++i)std::copy(flame[i].begin(),flame[i].end(),bank_bytes.begin()+16*i);
            std::vector<SpriteShift> shifts;
            std::array<size_t,2> slots{};
            bool inside_native=false;
            if(align_aircraft_exhaust(bank_bytes,sprites,effects,{},*nozzles,shifts,slots,inside_native)!=ExhaustAlignment::aligned)
                throw std::runtime_error("Flame pair did not resolve at pitch "+std::to_string(pitch)+
                    " bank "+std::to_string(bank)+" LOD offset "+std::to_string(lod)+" phase "+std::to_string(phase));
            require(inside_native && slots==std::array<size_t,2>{1,0},"Flame did not retain nozzle ownership");
            std::set<Pixel> expected_layer;
            for(unsigned i=0;i<2;++i){
                const auto [native,art,jet]=(*nozzles)[i^1];
                const auto shift=shifts[i];
                auto pixels=raster(flame[i],sprites,effects);
                std::set<Pixel> expected;
                float nearest=std::numeric_limits<float>::infinity();
                for(auto [x,y]:pixels)nearest=std::min(nearest,std::hypot(x+.5f-native.x,y+.5f-native.y));
                float point_x=0,point_y=0;
                unsigned points=0;
                for(auto [x,y]:pixels){
                    expected.emplace(x+shift.x,y+shift.y);
                    expected_layer.emplace(x+shift.x,y+shift.y);
                    if(std::hypot(x+.5f-native.x,y+.5f-native.y)==nearest){point_x+=x+.5f;point_y+=y+.5f;++points;}
                }
                require(points && std::abs(point_x/points+shift.x-art.x)<=.501f &&
                        std::abs(point_y/points+shift.y-art.y)<=.501f,"Flame stayed away from its authored nozzle");
                require(raster(flame[i],sprites,effects,shift)==expected,"Exhaust transform changed the ROM flame shape");
            }
            clip.ns=pairs+1;
            const auto plane=descriptor(sub.data(),root+lod,bank<0,0xf2);
            std::copy(plane.begin(),plane.end(),clip.sprites.begin());
            std::copy(bank_bytes.begin(),bank_bytes.end(),clip.sprites.begin()+16);
            wide->render(std::span(&clip,1),pairs+1,false,false);
            const auto scene=wide->view();
            if(!scene.exhaust_aligned || scene.player.draws.size()!=1 ||
                scene.player.draws.front().frame_address!=root+lod || scene.attached_exhaust.size()!=320*224)
                throw std::runtime_error("Scene lost aircraft or detached plume at pitch "+std::to_string(pitch)+
                    " bank "+std::to_string(bank)+" LOD offset "+std::to_string(lod)+" phase "+std::to_string(phase)+
                    " (draws="+std::to_string(scene.player.draws.size())+", plume size="+std::to_string(scene.attached_exhaust.size())+")");
            std::set<Pixel> actual_layer;
            for(unsigned y=0;y<224;++y)for(int x=0;x<320;++x)
                if(scene.attached_exhaust[y*320+x])actual_layer.emplace(x,y);
            require(actual_layer==expected_layer,"Scene retained stale or misplaced exhaust pixels after a pose/LOD transition");
            const auto opacity=phase?afterburner_opacity:255u;
            clip.throttle=phase?0xff:0x80;
            hd->render(std::span(&clip,1),++hd_frame,false,false);
            clip.throttle=0xff;
            const auto scene_hd=hd->view();
            require(scene_hd.exhaust_aligned && scene_hd.player.draws.size()==1 &&
                scene_hd.hd_exhaust.draws.size()==2 && scene_hd.attached_exhaust.empty() &&
                scene_hd.enemies.draws.empty(),"HD pair failed to replace the aligned ROM pair");
            require(std::none_of(scene_hd.fragments.begin(),scene_hd.fragments.end(),[](const auto& fragment){
                return ((fragment.raw>>4)&255)==0x80;
            }),"HD flames left original exhaust pixels behind");
            const auto paired=std::array{scene_hd.hd_exhaust.draws[0],scene_hd.hd_exhaust.draws[1]};
            const bool top_bank=((pitch==2 || pitch==3) && std::abs(bank)>=3) || (pitch==4 && std::abs(bank)>=2);
            for(unsigned i=0;i<2;++i){
                const auto& art=scene_hd.hd_exhaust.draws[i];
                const auto frame=pointer(main.data(),entry+(i^1)*4)+lod;
                require(art.frame_address==frame && art.root_frame_address==frame &&
                    art.flip_x==((i==0?bank<=0:bank<0)^top_bank) && !art.flip_y && art.opacity==opacity,
                    "HD flame changed frame, reflection or full-throttle opacity");
                all_flames.insert(frame);
                const auto entries=flames.supported_art();
                const auto item=std::find_if(entries.begin(),entries.end(),[&](const auto& value){return value.root==frame;});
                require(item!=entries.end() && item->attachment.has_value(),"HD flame has no mouth registration");
                const auto point=(*item->attachment);
                const float px=art.x+(art.flip_x?1-point[0]:point[0])*art.width;
                const float py=art.y+point[1]*art.height;
                const auto target=(*nozzles)[i^1].art;
                require(std::abs(px-target.x)<=.501f && std::abs(py-target.y)<=.501f,
                    "Registered HD flame mouth stayed away from the aircraft nozzle");
                const auto jet=art.plume;
                const auto other=paired[i^1].plume;
                const float vx=jet.tail.x-jet.mouth.x,vy=jet.tail.y-jet.mouth.y;
                const float ax=((*nozzles)[0].art.x+(*nozzles)[1].art.x)*.5f-pose->forward->x;
                const float ay=((*nozzles)[0].art.y+(*nozzles)[1].art.y)*.5f-pose->forward->y;
                require(jet.phase==phase+1 && jet.mouth.x==target.x && jet.mouth.y==target.y,
                    "Projected plume lost its phase or nozzle");
                require(std::abs(vx-(other.tail.x-other.mouth.x))<.001f &&
                    std::abs(vy-(other.tail.y-other.mouth.y))<.001f &&
                    vx*ax+vy*ay>0 && std::abs(vx*ay-vy*ax)<.01f,
                    "Projected plumes did not share the aircraft aft axis");
                const auto mask=scene_hd.hd_exhaust.visibility.subspan(art.mask_offset,(art.bottom-art.top+1)*art.mask_width);
                require(std::any_of(mask.begin(),mask.end(),[](uint8_t pixel){return pixel!=0;}),
                    "HD exhaust has no visible ownership cells");
            }
            require(SDL_RenderClear(renderer.get()),SDL_GetError());
            flames.draw(scene_hd.hd_exhaust,398);
            require(SDL_FlushRenderer(renderer.get()),SDL_GetError());
            if(!lod)for(const auto& art:paired){
                const auto [a,b,phase_id]=art.plume;
                const auto red=[&](float t){
                    const int x=39+int(a.x+(b.x-a.x)*t),y=int(a.y+(b.y-a.y)*t);
                    require(x>=0 && x<surface->w && y>=0 && y<surface->h,"Plume outside test surface");
                    return (static_cast<uint32_t*>(surface->pixels)[y*surface->pitch/4+x]>>16)&255;
                };
                require(red(.12f)>80 && red(.45f)>45 && red(.80f)>5 && red(.12f)>red(.80f),
                    "Rendered plume does not fade along the nozzle axis");
            }
            bank_bytes[16]=0x80;
            require(align_aircraft_exhaust(bank_bytes,sprites,effects,{},*nozzles,shifts,slots,inside_native)==ExhaustAlignment::unmatched,
                    "A single flame was given an ambiguous registration");
            if(std::abs(bank)==5 && lod==0){
                // The first boost frame may still have the previous object's
                // coordinates. Only trust a pair with both identities present.
                for(unsigned i=0;i<2;++i){
                    auto stale=flame[i];
                    write(stale,2,read(stale,2)-60);
                    std::copy(stale.begin(),stale.end(),clip.sprites.begin()+16*(i+1));
                    clip.sprite_identity[i+1]={SpriteOwner::object,paired[i].frame_address};
                }
                hd->render(std::span(&clip,1),++hd_frame,false,false);
                const auto boost=hd->view();
                require(boost.hd_exhaust.draws.size()==2,"First boost frame lost its registered flames");
                for(unsigned i=0;i<2;++i){
                    const auto& art=boost.hd_exhaust.draws[i];
                    require(art.x==paired[i].x && art.y==paired[i].y,"First boost frame used stale coordinates");
                    clip.sprite_identity[i+1]={};
                }
                hd->render(std::span(&clip,1),++hd_frame,false,false);
                require(hd->view().hd_exhaust.draws.empty(),"Unidentified distant pair snapped to the player");
            }
            if(std::abs(bank)>=4)for(unsigned i=0;i<2;++i){
                // Either object can disappear first. Keep the surviving
                // phase at the same nozzle it occupied in the pair.
                std::copy(flame[i].begin(),flame[i].end(),clip.sprites.begin()+16);
                clip.sprites[32]=0x80;
                hd->render(std::span(&clip,1),++hd_frame,false,false);
                const auto solo=hd->view();++singles;
                require(solo.exhaust_aligned && solo.hd_exhaust.draws.size()==1 &&
                    solo.enemies.draws.empty() && solo.player.draws.size()==1,
                    "A lone banked HD flame lost its attachment or gained a partner");
                const auto& art=solo.hd_exhaust.draws.front();
                require(art.frame_address==paired[i].frame_address && art.flip_x==paired[i].flip_x &&
                    art.x==paired[i].x && art.y==paired[i].y &&
                    art.plume.phase==paired[i].plume.phase &&
                    art.plume.tail.x==paired[i].plume.tail.x && art.plume.tail.y==paired[i].plume.tail.y,
                    "A lone HD flame changed nozzles during an extreme bank");
            }
            ++pairs;mirrored+=bank<0;
        }
    }
    require(all_flames.size()==90,"The two phases and all LODs did not exercise every HD frame");
    // One visible flame stays in the regular layer while the neutral
    // airframe keeps its HD draw and stops independent interpolation.
    const auto neutral=descriptor(sub.data(),0x100a0,false,0xf2);
    const unsigned neutral_flames=pointer(main.data(),0x29018+2*4);
    auto flame=descriptor(sub.data(),pointer(main.data(),neutral_flames),false,0x80);
    place(flame,raster(flame,sprites,effects),aircraft.exhaust(*match(0x100a0,false))->front().native);
    std::copy(neutral.begin(),neutral.end(),clip.sprites.begin());
    std::copy(flame.begin(),flame.end(),clip.sprites.begin()+16);
    clip.sprites[32]=0x80;clip.throttle=0x80;clip.ns=pairs+1;
    wide->render(std::span(&clip,1),pairs+1,false,false);
    const auto single=wide->view();
    require(single.player.draws.size()==1,"a single native flame reverted the HD airframe");
    require(!single.exhaust_aligned && single.attached_exhaust.empty(),"a single native flame moved away from its native layer");
    require(!single.flight.aircraft.present,"aircraft motion detached from an unmatched flame");
    require(std::any_of(single.fragments.begin(),single.fragments.end(),[](const auto& fragment){
        return ((fragment.raw>>4)&255)==0x80;
    }),"an unmatched flame disappeared from the native layer");
    std::cout<<"HD afterburner: "<<all_flames.size()<<" frames across "<<pairs<<" nozzle-aligned pairs and "<<singles<<" single flames.\n";
    std::cout<<"Aircraft exhaust: "<<pairs<<" pose/LOD/phase pairs ("<<mirrored<<" mirrored), nozzle projection and native flame raster passed.\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
