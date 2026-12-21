#include "frontend/native_player_aircraft.hpp"
#include "frontend/native_settings.hpp"
#include "frontend/sprite_pack.hpp"
#include "hwvideo/wide_scene.hpp"

#include <array>
#include <iostream>
#include <memory>
#include <set>

namespace {

void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

unsigned word(const RomLoader& rom,unsigned address) {
    return unsigned(rom.rom[address])<<8|rom.rom[address+1];
}

std::array<uint16_t,8> descriptor(const Roms& rom,unsigned frame,bool flip_x,bool flip_y,
        bool scan_left=false,bool scan_up=false,unsigned palette=0xcb) {
    const auto& sub=rom.subcpu;
    const unsigned width=word(sub,frame),height=word(sub,frame+2)+1,pitch=word(sub,frame+8);
    const bool reverse_words=flip_x!=scan_left,reverse_rows=flip_y!=scan_up;
    const unsigned start=word(sub,frame+6)+(reverse_words?pitch-1:0)+(reverse_rows?word(sub,frame+10):0);
    const unsigned stride=(reverse_rows?0u-pitch:pitch)&0x7f;
    const unsigned x=42+(scan_left?width-1:0),y=std::min(24u,256-height)+(scan_up?height-1:0);
    return {uint16_t(word(sub,frame+4)|(256+y)),uint16_t(start),
        uint16_t((stride<<9)|(x+190)),0x2200,
        uint16_t(512|(scan_left?0:0x2000)|(scan_up?0:0x8000)|
            (reverse_words?0:0x4000)|(reverse_rows?0x1000:0)),
        uint16_t(height-1),uint16_t(palette),0};
}

void copy_descriptor(Presentation::SceneClip& clip,unsigned slot,const std::array<uint16_t,8>& words) {
    for(unsigned i=0;i<words.size();++i) {
        clip.sprites[slot*16+i*2]=uint8_t(words[i]>>8);
        clip.sprites[slot*16+i*2+1]=uint8_t(words[i]);
    }
}

unsigned rearm_palette(unsigned frame) {
    if (frame < 0x1d770) return 0x6f;
    if (frame == 0x1d770) return 0x46;
    if (frame == 0x1d780) return 0x70;
    return 0x8c;
}

void check_textures(SDL_Renderer* renderer,SDL_Surface* screen,Frontend::NativePlayerAircraft& pack,
        const Roms& rom,const Presentation::EnemyAircraftAssets& catalog,unsigned (*palette_for)(unsigned)=nullptr) {
    require(SDL_SetRenderScale(renderer,2,2),SDL_GetError());
    require(SDL_SetRenderDrawColor(renderer,0,0,0,255),SDL_GetError());
    for(const auto& pose:pack.poses())for(unsigned distance=0;distance<=pose.lods.size();++distance){
        const unsigned frame=distance?pose.lods[distance-1].frame_address:pose.root_frame_address;
        const auto words=descriptor(rom,frame,true,false,false,false,pose.palette.value_or(palette_for?palette_for(frame):0xcb));
        auto draw=catalog.match(words,0,223,INT32_MIN,pack.supported_art(),
            Presentation::SpriteOwner::unknown,frame).value();
        draw.mask_x=draw.x;draw.mask_width=draw.width;
        const std::vector<uint8_t> mask(draw.width*(draw.bottom-draw.top+1),1);
        const Presentation::PlayerAircraftScene scene{{&draw,1},mask};
        require(SDL_RenderClear(renderer),SDL_GetError());
        // The non-rotated software path uses the lazy reflected texture.
        if(!distance){
            pack.draw(scene,398);
            require(SDL_FlushRenderer(renderer),SDL_GetError());
            require(SDL_RenderClear(renderer),SDL_GetError());
        }
        // Exercise the transformed world path with a mirrored HD texture.
        const Presentation::FlightMotion motion{7,4,0.5f};
        const Frontend::CameraTransform camera(398,{},motion);
        pack.draw(scene,398,0,0,&camera);
        require(SDL_FlushRenderer(renderer),SDL_GetError());
        bool changed=false;
        for(int y=0;y<screen->h && !changed;++y) {
            const auto* row=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(screen->pixels)+y*screen->pitch);
            changed=std::any_of(row,row+screen->w,[](uint32_t pixel){return pixel&0x00ffffff;});
        }
        if(!changed){
            std::cerr<<"Empty HD draw at frame 0x"<<std::hex<<frame<<std::dec<<"; "<<draw.width<<"x"<<draw.height<<'\n';
            throw std::runtime_error("registered HD art rendered no pixels at this ROM distance");
        }
    }
}

void check_surface_bands(const Roms& rom){
    // Compare a full clip against serial clips whose boundaries do not
    // coincide with the parallel bands. Keep the road and palette identical.
    auto clip=std::make_unique<Presentation::SceneClip>();
    clip->display=true;clip->mode=0x10;clip->road_control=4;
    clip->sprites[0]=0x80;clip->bottom=223;clip->palette.fill(0x7777);
    clip->roll=23;clip->camera_x=31;
    auto art=std::make_unique<Presentation::EnvironmentArt>();
    for(size_t i=0;i<art->ground.values.size();++i){
        art->ground.values[i]=uint8_t(i*13+i/512);
        art->sky.values[i]=uint8_t(i*7);
    }
    std::vector<Presentation::SceneClip> strips;
    for(unsigned y=0;y<224;y+=19){
        auto& section=strips.emplace_back(*clip);
        section.top=y;section.bottom=std::min(y+18,223u);section.ns=y;
    }
    Presentation::WideScene full(rom,398),serial(rom,398);
    full.environment_detail(true,true,art.get());
    serial.environment_detail(true,true,art.get());
    full.render({clip.get(),1},37,false);
    serial.render(strips,37,false);
    const auto a=full.view(),b=serial.view();
    require(a.ready && b.ready && std::ranges::equal(a.background,b.background) &&
        std::ranges::equal(a.sprites,b.sprites) && std::ranges::equal(a.protection,b.protection) &&
        std::ranges::equal(a.ground_indices,b.ground_indices),"HD surface band mismatch");
    require(std::ranges::any_of(a.background,[&](auto c){return c!=a.background.front();}),
            "HD material fixture has no visible shading");
}

void check_composition(const Roms& rom,std::span<const Presentation::SpriteArtSelection> selections,unsigned neutral) {
    Presentation::WideScene scene(rom,398),original(rom,398);
    scene.enemy_aircraft(selections);
    auto clip=std::make_unique<Presentation::SceneClip>();
    clip->display=true;clip->top=0;clip->bottom=223;clip->ns=1;
    clip->palette.fill(0x7777);
    const auto target=descriptor(rom,neutral,false,false);
    // Project the same hardware descriptor partly beyond the safe area.
    Presentation::WideDescriptor projected;
    copy_descriptor(*clip,0,target);
    clip->sprites[16]=0x80;
    std::copy_n(clip->sprites.begin(),16,projected.bytes.begin());
    projected.x=-9;
    clip->extended_sprites={projected};
    scene.render({clip.get(),1},1,false);
    const auto view=scene.view();
    require(view.enemies.draws.size()==1 && view.enemies.draws.front().mask_x==-9,
        "enemy draw lost its widescreen anchor");
    require(std::count(view.enemies.visibility.begin(),view.enemies.visibility.end(),1)>0,
        "enemy ownership is empty");

    // Put an opaque native copy in front. Its different flags make it
    // ineligible for HD art, so its pixels and the native stack stay intact.
    auto native=target;
    native[3]|=0x4000;
    copy_descriptor(*clip,0,target);
    copy_descriptor(*clip,1,native);
    clip->sprites[32]=0x80;
    clip->extended_sprites.clear();clip->ns=2;
    scene.render({clip.get(),1},2,false);
    original.render({clip.get(),1},2,false);
    const auto hd=scene.view(),arcade=original.view();
    const auto& draw=hd.enemies.draws.front();
    unsigned front_pixels=0,art_cells=0;
    for(unsigned y=draw.top;y<=draw.bottom;++y)for(unsigned x=0;x<draw.mask_width;++x) {
        const auto index=y*hd.width+hd.origin+draw.mask_x+x;
        const bool owns=hd.enemies.visibility[draw.mask_offset+(y-draw.top)*draw.mask_width+x];
        if(arcade.heads[index]!=UINT32_MAX) {
            require(!owns && hd.sprites[index]==arcade.sprites[index],"HD enemy covered a later native sprite pixel");
            ++front_pixels;
        } else art_cells+=owns;
    }
    require(front_pixels && art_cells,"occlusion check did not exercise both sides");
}

void check_pack(SDL_Renderer* renderer,SDL_Surface* screen,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog,const char* manifest,size_t count,unsigned neutral) {
    Frontend::NativePlayerAircraft pack(renderer);
    if(!pack.load_pack(manifest,&catalog))throw std::runtime_error(pack.load_error());
    const auto selections=pack.supported_art();
    require(selections.size()==count,"expected a complete enemy pose pack");
    std::set<unsigned> distance_frames;
    unsigned instances=0;
    for(const auto& pose:pack.poses()) {
        std::vector<unsigned> frames{pose.root_frame_address};
        for(const auto& lod:pose.lods)frames.push_back(lod.frame_address);
        require(frames.size()==5,"missing distance frame registration");
        for(const auto frame:frames) {
            require(distance_frames.insert(frame).second,"duplicate distance frame");
            for(unsigned flags=0;flags<16;++flags) {
                const bool flip_x=flags&1,flip_y=flags&2,left=flags&4,up=flags&8;
                const auto words=descriptor(rom,frame,flip_x,flip_y,left,up,pose.palette.value_or(0xcb));
                const auto draw=catalog.match(words,0,223,INT32_MIN,selections);
                require(draw && draw->frame_address==frame && draw->root_frame_address==pose.root_frame_address,
                    "hardware orientation or distance record did not resolve to the authored pose");
                require(draw->x==42 && draw->y==int(std::min(24u,256-draw->source_height)) && draw->width==word(rom.subcpu,frame) &&
                    draw->height==word(rom.subcpu,frame+2)+1 && draw->flip_x==flip_x && draw->flip_y==flip_y,
                    "sprite extent or reflection changed with hardware scan direction");
                ++instances;
            }
        }
    }
    check_composition(rom,selections,neutral);
    check_textures(renderer,screen,pack,rom,catalog);
    std::cout<<"Enemy aircraft 0x"<<std::hex<<neutral<<std::dec<<": "<<distance_frames.size()<<" real-ROM frames, "<<instances
             <<" orientation/scan combinations, mirrored HD draws at each LOD, widescreen anchoring and native occlusion passed.\n";
}
void check_projectiles(SDL_Renderer* renderer,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog) {
    const Presentation::ProjectileArt art({rom.maincpu.rom,rom.maincpu.length});
    std::set<unsigned> registered;
    for(const auto* path:{Frontend::hd_missiles_manifest,Frontend::hd_explosions_manifest}){
        Frontend::NativePlayerAircraft pack(renderer);
        if(!pack.load_pack(path,&catalog))throw std::runtime_error(pack.load_error());
        require(pack.poses().size()==(path==Frontend::hd_missiles_manifest?23u:56u),"incomplete projectile effect pack");
        for(const auto& entry:pack.poses()){
            const auto root=entry.root_frame_address;
            const auto source=std::find_if(art.entries().begin(),art.entries().end(),[&](const auto& p){return p.root==root;});
            require(source!=art.entries().end() && source->palettes.any(),"projectile root lacks ROM palette coverage");
            unsigned palette=0;
            while(!source->palettes[palette])++palette;
            if(source->shared_shadow)palette=0x2c;  // Both owners use this palette.
            const auto owner=source->trail?Presentation::SpriteOwner::missile_trail:Presentation::SpriteOwner::object;
            require(entry.lods.size()==4,"missing projectile distance registration");
            for(unsigned i=0;i<5;++i){
                const auto frame=i?entry.lods[i-1].frame_address:root;
                require(registered.insert(frame).second,"duplicate projectile registration");
                for(unsigned flags=0;flags<16;++flags){
                    auto words=descriptor(rom,frame,flags&1,flags&2,flags&4,flags&8,palette);
                    const auto draw=catalog.match(words,0,223,INT32_MIN,pack.supported_art(),owner,frame);
                    if(!draw)std::cerr<<"Missing projectile match at 0x"<<std::hex<<frame<<std::dec<<" scan "<<flags<<'\n';
                    require(draw && draw->root_frame_address==root && draw->frame_address==frame,
                        "projectile LOD or scan direction did not resolve");
                    if(source->shared_shadow){
                        for(auto native:{Presentation::SpriteOwner::missile_shadow,Presentation::SpriteOwner::unknown})
                            require(!catalog.match(words,0,223,INT32_MIN,pack.supported_art(),native,frame),
                                "shared crash frame stole an original missile shadow");
                    }
                    if(root==0x1df00){
                        // Stage 18 uses the $555C palette, including a large
                        // right-to-left scan when the missile exits on the left.
                        auto edge=words;
                        edge[6]=7;
                        edge[3]=0x1000|131;
                        edge[4]=(edge[4]&0xf800)|131;
                        const int anchor=flags&4?43:-80;
                        const auto missile=catalog.match(edge,0,223,anchor,pack.supported_art(),owner,frame);
                        require(missile && missile->frame_address==frame && missile->root_frame_address==root &&
                            missile->palette==7 && missile->flip_x==bool(flags&1) &&
                            missile->flip_y==bool(flags&2),"Stage 18 missile reverted to original art");
                        if(!i && (flags&4))require(missile->x<0 && missile->x+int(missile->width)==44,
                            "Stage 18 left-edge missile moved");
                        edge[6]=0xfe;
                        require(!catalog.match(edge,0,223,anchor,pack.supported_art(),owner,frame),
                            "Unregistered missile palette accepted");
                    }
                    words[3]|=0x4000;
                    require(!catalog.match(words,0,223,INT32_MIN,pack.supported_art(),owner,frame),
                        "replacement sprite stole a hardware shadow");
                }
            }
        }
    }
    require(registered.size()==395,"expected all 395 missile and explosion records");
    std::cout<<"Missiles and explosions: 395 ROM records, 6320 orientation/scan combinations, shared and hardware shadow exclusion passed.\n";
}
void check_rearm(SDL_Renderer* renderer,SDL_Surface* screen,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog) {
    const std::array paths{Frontend::hd_tanker_manifest,Frontend::hd_carrier_manifest};
    std::set<unsigned> frames;
    for(const auto* path:paths){
        const bool tanker=path==Frontend::hd_tanker_manifest;
        Frontend::NativePlayerAircraft pack(renderer);
        if(!pack.load_pack(path,&catalog))throw std::runtime_error(pack.load_error());
        require(pack.poses().size()==(tanker?12u:1u),"incomplete rearm pack");
        for(const auto& pose:pack.poses()){
            require(pose.lods.size()==(tanker?0u:4u),"boom cels and carrier LODs confused");
            for(unsigned i=0;i<=pose.lods.size();++i){
                const auto frame=i?pose.lods[i-1].frame_address:pose.root_frame_address;
                require(frames.insert(frame).second,"duplicate rearm frame");
                for(unsigned flags=0;flags<16;++flags){
                    const bool mirror=flags&1;
                    auto words=descriptor(rom,frame,mirror,flags&2,flags&4,flags&8,rearm_palette(frame));
                    const auto draw=catalog.match(words,0,223,INT32_MIN,pack.supported_art(),
                        Presentation::SpriteOwner::object,frame);
                    require(draw && draw->frame_address==frame && draw->root_frame_address==pose.root_frame_address &&
                        draw->flip_x==mirror && draw->flip_y==bool(flags&2),"rearm frame failed to resolve or reflect");
                    words[6]^=1;
                    require(!catalog.match(words,0,223,INT32_MIN,pack.supported_art()),"rearm art accepted the wrong palette");
                }
            }
        }
        if(!tanker){
            constexpr unsigned frame=0x19c70;
            // The centered HD strip must move under the native smoke mask.
            {
                auto words=descriptor(rom,frame,false,false,false,false,rearm_palette(frame));
                auto deck=catalog.match(words,0,223,INT32_MIN,pack.supported_art(),
                    Presentation::SpriteOwner::object,frame).value();
                deck.x=deck.mask_x=40;deck.y=deck.top=50;deck.bottom=167;
                deck.width=deck.mask_width=240;deck.height=118;
                std::vector<uint8_t> mask(240*118,1);
                for(int y=62;y<72;++y)for(int x=117;x<123;++x)mask[y*240+x]=0;
                require(SDL_SetRenderScale(renderer,2,2)&&SDL_SetRenderDrawColor(renderer,0,0,0,255)
                    &&SDL_RenderClear(renderer),SDL_GetError());
                pack.draw({{&deck,1},mask},320,0,0,nullptr,nullptr,{1,0},30);
                require(SDL_FlushRenderer(renderer),SDL_GetError());
                const auto* row=reinterpret_cast<const uint32_t*>(
                    static_cast<const uint8_t*>(screen->pixels)+234*screen->pitch);
                require(!(row[320]&0xffffff) && (row[380]&0xffffff) && (row[300]&0xffffff),
                    "carrier alignment moved the native smoke cutout");
            }
            constexpr int left=-196,anchor=-60;
            constexpr unsigned zoom=173;
            auto words=descriptor(rom,frame,false,false,false,false,rearm_palette(frame));
            words[1]+=6;
            words[2]=uint16_t((words[2]&0xfe00)|(190+anchor));
            words[3]=uint16_t(0x1000|zoom);
            words[4]=uint16_t(0xe000|zoom);
            const auto draw=catalog.match(words,0,223,anchor,pack.supported_art(),
                Presentation::SpriteOwner::object,frame,{},false,left);
            require(draw && draw->x==left && draw->frame_address==frame &&
                draw->width==(240*512+zoom-1)/zoom,"clipped carrier lost its full HD registration");
            require(!catalog.match(words,0,223,anchor,pack.supported_art(),
                Presentation::SpriteOwner::object,frame),"clipped carrier matched without its projection");
            ++words[1];
            require(!catalog.match(words,0,223,anchor,pack.supported_art(),
                Presentation::SpriteOwner::object,frame,{},false,left),"clipped carrier accepted an unrelated source word");
        }
        check_textures(renderer,screen,pack,rom,catalog,rearm_palette);
    }
    require(frames.size()==17,"expected all 17 rearm frames");
    for(unsigned frame=0x1d770;frame<=0x1d820;frame+=16)
        require(frames.contains(frame),"missing tanker part or boom cel");
    for(unsigned frame=0x19c70;frame<=0x19cb0;frame+=16)
        require(frames.contains(frame),"missing carrier distance frame");
    std::cout<<"Rearm HD: 12 tanker frames, 5 carrier distance frames, 272 orientation/scan combinations and HD texture draws passed.\n";
}
unsigned service_palette(unsigned frame) {
    if(frame>=0x1f270)return 0x65;
    if(frame>=0x1f180)return 0xc1;
    if(frame>=0x1ee70)return 0xcf;
    return 0x55;
}

void check_ground_service(SDL_Renderer* renderer,SDL_Surface* screen,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog) {
    Frontend::NativePlayerAircraft service(renderer),ground(renderer),combined(renderer);
    const std::array<std::filesystem::path,2> manifests{Frontend::hd_ground_manifest,Frontend::hd_ground_service_manifest};
    if(!service.load_pack(manifests[1],&catalog))throw std::runtime_error(service.load_error());
    if(!ground.load_pack(manifests[0],&catalog))throw std::runtime_error(ground.load_error());
    if(!combined.load_packs(manifests,&catalog))throw std::runtime_error(combined.load_error());
    require(service.poses().size()==12,"missing ground service pose");
    std::set<unsigned> frames;
    for(const auto& pose:service.poses()){
        require(pose.lods.size()==4,"incomplete ground service LODs");
        for(unsigned i=0;i<=pose.lods.size();++i){
            const auto frame=i?pose.lods[i-1].frame_address:pose.root_frame_address;
            require(frames.insert(frame).second,"duplicate ground service frame");
            for(unsigned flags=0;flags<16;++flags){
                const auto words=descriptor(rom,frame,flags&1,flags&2,flags&4,flags&8,service_palette(frame));
                const auto draw=catalog.match(words,0,223,INT32_MIN,service.supported_art(),
                    Presentation::SpriteOwner::object,frame);
                require(draw && draw->frame_address==frame && draw->root_frame_address==pose.root_frame_address &&
                    draw->flip_x==bool(flags&1) && draw->flip_y==bool(flags&2),"ground service frame or reflection did not resolve");
            }
        }
    }
    require(frames.size()==60,"expected all ground service records");
    check_textures(renderer,screen,service,rom,catalog,service_palette);
    for(const unsigned frame:{0x1ee70u,0x1eec0u}) {
        auto raster=[&](Frontend::NativePlayerAircraft& pack,unsigned palette){
            const auto words=descriptor(rom,frame,false,false,false,false,palette);
            const auto match=catalog.match(words,0,223,INT32_MIN,pack.supported_art());
            if(!match)return std::vector<uint8_t>{};
            auto draw=*match;
            draw.mask_x=draw.x;draw.mask_width=draw.width;
            const std::vector<uint8_t> mask(draw.width*(draw.bottom-draw.top+1),1);
            require(SDL_RenderClear(renderer),SDL_GetError());
            pack.draw({{&draw,1},mask},398);
            require(SDL_FlushRenderer(renderer),SDL_GetError());
            const auto* pixels=static_cast<const uint8_t*>(screen->pixels);
            return std::vector<uint8_t>(pixels,pixels+screen->pitch*screen->h);
        };
        require(raster(service,0xd5).empty() && raster(ground,0xcf).empty(),
            "ground and service toggles are not independent for shared truck art");
        const auto normal=raster(ground,0xd5),rearm=raster(service,0xcf);
        require(!normal.empty() && !rearm.empty() && normal!=rearm,"truck palette variants did not render differently");
        require(normal==raster(combined,0xd5) && rearm==raster(combined,0xcf),
            "combined scene pack changed the selected truck artwork");
    }
    const std::array duplicate{manifests[1],manifests[1]};
    require(!combined.load_packs(duplicate,&catalog) && combined.supported_art().size()==23,
        "duplicate root and palette replaced the accepted pack");
    std::cout<<"Ground service: 60 records, 960 orientations, texture draws, and independent shared truck palettes passed.\n";
}
void check_vulcan_and_targeting(SDL_Renderer* renderer,SDL_Surface* screen,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog) {
    using namespace Presentation;
    Frontend::NativePlayerAircraft vulcan(renderer),targeting(renderer),radar(renderer);
    const std::vector<std::filesystem::path> vulcan_paths(std::begin(Frontend::hd_vulcan_manifests),std::end(Frontend::hd_vulcan_manifests));
    const std::vector<std::filesystem::path> targeting_paths(std::begin(Frontend::hd_targeting_manifests),std::end(Frontend::hd_targeting_manifests));
    if(!vulcan.load_packs(vulcan_paths,&catalog))throw std::runtime_error(vulcan.load_error());
    if(!targeting.load_packs(targeting_paths,&catalog))throw std::runtime_error(targeting.load_error());
    const std::array<std::filesystem::path,3> radar_paths{
        Frontend::hd_radar_manifests[0],Frontend::hd_radar_manifests[1],Frontend::hd_target_lock_manifest};
    if(!radar.load_packs(radar_paths,&catalog))throw std::runtime_error(radar.load_error());
    require(vulcan.poses().size()==10 && vulcan.supported_roots().size()==5 &&
        targeting.poses().size()==45 && targeting.supported_roots().size()==27,"Incorrect Vulcan or targeting pack coverage");
    require(radar.poses().size()==45 && radar.supported_roots().size()==27,"Incorrect radar and lock pack coverage");
    require(SDL_SetRenderScale(renderer,2,2) && SDL_SetRenderDrawColor(renderer,8,16,24,255),SDL_GetError());
    for(auto* pack:{&vulcan,&targeting,&radar})for(const auto& pose:pack->poses()){
        const auto frame=pose.root_frame_address;
        const auto palette=pose.palette.value();
        const auto owner=palette==0xf1?SpriteOwner::target_lock:
            palette==0x1d || palette==0x1e?SpriteOwner::radar_marker:SpriteOwner::object;
        for(unsigned flags=0;flags<16;++flags){
            const auto words=descriptor(rom,frame,flags&1,flags&2,flags&4,flags&8,palette);
            const auto draw=catalog.match(words,0,223,INT32_MIN,pack->supported_art(),owner,frame);
            require(draw && draw->frame_address==frame && draw->palette==palette &&
                draw->flip_x==bool(flags&1) && draw->flip_y==bool(flags&2),
                "Vulcan or targeting frame, palette or reflection did not resolve");
            if(owner==SpriteOwner::radar_marker){
                require(draw->screen_space && !catalog.match(words,0,223,INT32_MIN,pack->supported_art(),
                    SpriteOwner::object,frame) && !catalog.match(words,0,223,INT32_MIN,pack->supported_art(),owner,0),
                    "Radar artwork escaped its published screen-space descriptor");
            }
            if(palette==0xf1){
                for(auto other:{SpriteOwner::unknown,SpriteOwner::object})
                    require(!catalog.match(words,0,223,INT32_MIN,pack->supported_art(),other,frame),
                        "Targeting pack replaced a player shadow or an unknown sprite");
            }
        }
        const auto words=descriptor(rom,frame,false,false,false,false,palette);
        auto draw=catalog.match(words,0,223,INT32_MIN,pack->supported_art(),owner,frame).value();
        draw.mask_x=draw.x;draw.mask_width=draw.width;
        const std::vector<uint8_t> mask(draw.width*(draw.bottom-draw.top+1),1);
        require(SDL_RenderClear(renderer),SDL_GetError());
        pack->draw({{&draw,1},mask},398);
        require(SDL_FlushRenderer(renderer),SDL_GetError());
        bool changed=false;
        const uint32_t base=SDL_MapSurfaceRGB(screen,8,16,24);
        for(int y=0;y<screen->h && !changed;++y){
            const auto* row=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(screen->pixels)+y*screen->pitch);
            changed=std::any_of(row,row+screen->w,[&](uint32_t value){return value!=base;});
        }
        require(changed!=catalog.blank(frame),"HD texture changed native blank LOD behavior or lost its visible art");
    }

    WideScene original(rom,398),hd(rom,398);
    hd.enemy_aircraft(targeting.supported_art());
    auto clip=std::make_unique<SceneClip>();
    clip->display=true;clip->top=0;clip->bottom=223;clip->ns=1;
    clip->palette.fill(0x7777);
    clip->palette[0xf1c]=0x7fff;
    auto shared=descriptor(rom,0x11ea0,false,false,false,false,0xf1);
    copy_descriptor(*clip,0,shared);
    shared[2]+=80;
    copy_descriptor(*clip,1,shared);
    clip->sprites[32]=0x80;
    clip->sprite_identity[0]={SpriteOwner::object,0x11ea0};
    clip->sprite_identity[1]={SpriteOwner::target_lock,0x11ea0};
    original.render({clip.get(),1},1,false);
    hd.render({clip.get(),1},1,false);
    const auto before=original.view(),after=hd.view();
    require(after.enemies.draws.size()==1 && after.enemies.draws.front().x==122,
        "Only the lock marker may be detached from the shared shadow art");
    unsigned witness=0;
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<115;++x){
        const auto index=y*398+x+39;
        require(before.sprites[index]==after.sprites[index],"Original player shadow pixels changed");
        witness+=before.sprites[index]!=0;
    }
    require(witness>0,"Player shadow comparison never reached a sprite pixel");
    require(after.enemies.draws.front().tint==0xffffff,"Target lock lost its white arcade palette");
    clip->ns=2;
    clip->palette[0xf1c]=0;
    hd.render({clip.get(),1},2,false);
    require(hd.view().enemies.draws.size()==1 && hd.view().enemies.draws.front().tint==0,
        "Target lock did not follow the changed arcade palette");
    std::cout<<"Vulcan and targeting: 32 frame IDs, 55 palette registrations, transparent LODs and original shadow passed.\n"
        <<"Gameplay radar: 18 frame IDs and both flash palettes resolve only to the radar owner.\n";
}

void check_player_damage(const Roms& rom,const Presentation::EnemyAircraftAssets& catalog,
        std::span<const Presentation::SpriteArtSelection> art) {
    using namespace Presentation;
    unsigned poses=0,breakup=0,shared=0,debris=0;
    std::set<unsigned> frames;
    for(const auto& selection:art)if(selection.player_damage){
        const unsigned frame=selection.root,palette=selection.palette.value();
        require(frames.insert(frame).second,"Duplicate player damage frame");
        const bool overlay=palette==0xa2;
        const auto owner=overlay?SpriteOwner::player_debris:SpriteOwner::player_damage;
        debris+=overlay;
        poses+=!overlay;
        breakup+=palette==0x15;
        for(unsigned flags=0;flags<16;++flags){
            const auto words=descriptor(rom,frame,flags&1,flags&2,flags&4,flags&8,palette);
            const auto draw=catalog.match(words,0,223,INT32_MIN,art,owner,frame,{},overlay);
            if(palette==0xf2){
                auto impact=words;
                impact[6]=0x2c;
                const auto falling=catalog.match(impact,0,223,INT32_MIN,art,owner,frame);
                require(falling && falling->player_damage && falling->palette==0x2c &&
                    falling->root_frame_address==frame && selection.matches(frame,falling->palette,true) &&
                    falling->flip_x==bool(flags&1) && falling->flip_y==bool(flags&2),
                    "Impact palette lost the HD airframe or its reflection");
                require(!catalog.match(impact,0,223,INT32_MIN,art,SpriteOwner::object,frame) &&
                    !catalog.match(impact,0,223,INT32_MIN,art,owner,frame+16),
                    "Impact palette matched without exact player ownership");
            }
            require(draw && draw->player_damage && draw->frame_address==frame &&
                draw->flip_x==bool(flags&1) && draw->flip_y==bool(flags&2),
                "Player damage frame, LOD or reflection did not resolve");
            for(auto owner:{SpriteOwner::unknown,SpriteOwner::object}){
                const auto other=catalog.match(words,0,223,INT32_MIN,art,owner,frame);
                require(!other || !other->player_damage,"Player damage art leaked onto a shared sprite");
                if(!overlay && flags==0 && owner==SpriteOwner::object && other)++shared;
            }
            if(overlay){
                const auto fire=catalog.match(words,0,223,INT32_MIN,art,owner,frame);
                require(fire && !fire->player_damage,"Metal overlay displaced the companion effect");
                require(!catalog.match(words,0,223,INT32_MIN,art,SpriteOwner::object,frame,{},true),
                    "Metal overlay leaked onto a shared effect");
            }
            const auto missing=catalog.match(words,0,223,INT32_MIN,art,owner,0,{},overlay);
            require(!missing || !missing->player_damage,"Damage sprite was replaced without a resolved frame ID");
        }
    }
    require(poses==265 && breakup==15 && shared==15 && debris==20,"F-14 damage or shared breakup coverage is incomplete");
    // Stage 22 crash explosion after the native scaler skips its bottom rows.
    constexpr unsigned explosion=0x187d0, palette=0xa2;
    constexpr int original_bottom=259;
    std::array<uint16_t,8> clipped{0x09e1,0x48b8,0xd4d9,0x1152,0x7152,0xe1,palette,0};
    const auto at_edge=[&](SpriteOwner owner,unsigned frame,int bottom){
        return catalog.match(clipped,0,223,27,art,owner,frame,{},false,27,bottom);
    };
    const auto explosion_draw=at_edge(SpriteOwner::player_damage,explosion,original_bottom);
    require(explosion_draw && !explosion_draw->player_damage && explosion_draw->frame_address==explosion &&
        explosion_draw->y==original_bottom-int(explosion_draw->height)+1 && explosion_draw->bottom==223,
        "Clipped crash explosion reverted to Original or lost its projected origin");
    require(!at_edge(SpriteOwner::object,explosion,original_bottom) &&
        !at_edge(SpriteOwner::player_damage,explosion+0x10,original_bottom) &&
        !at_edge(SpriteOwner::player_damage,explosion,INT32_MIN),
        "Clipped crash explosion matched without its owner, exact frame and projection");
    auto crash=std::make_unique<SceneClip>();
    crash->display=true;crash->top=0;crash->bottom=223;
    crash->sprites[16]=0x80;
    crash->sprite_identity[0]={SpriteOwner::player_damage,explosion,27,original_bottom};
    copy_descriptor(*crash,0,clipped);
    WideScene scene(rom,398);
    scene.enemy_aircraft(art);
    scene.player_aircraft(false,1u<<unsigned(Effect::explosion));
    scene.render({crash.get(),1},1,false);
    const auto effects=scene.view().enemies;
    require(effects.draws.size()==1 && effects.draws.front().frame_address==explosion &&
        effects.draws.front().opacity==explosion_opacity &&
        std::any_of(effects.visibility.begin(),effects.visibility.end(),[](auto pixel){return pixel!=0;}),
        "Clipped HD explosion lost its visible translucent draw");
    // The falling airframe switches to the live impact palette before breakup.
    crash->sprite_identity[0]={SpriteOwner::player_damage,0x10150};
    copy_descriptor(*crash,0,descriptor(rom,0x10150,true,false,false,false,0x2c));
    crash->palette[0x2ce]=0x000f;
    crash->ns=2;
    scene.render({crash.get(),1},2,false);
    const auto hull=scene.view().enemies.draws;
    require(hull.size()==1 && hull.front().player_damage && hull.front().flip_x &&
        hull.front().tint!=0xffffff && hull.front().tint!=0,"Impact lost its HD hull or live tint");
    ++clipped[1];
    require(!at_edge(SpriteOwner::player_damage,explosion,original_bottom),
        "Clipped crash explosion accepted an unrelated source word");
    std::cout<<"F-14 damage: 265 airframe and 20 companion records, including scan/reflection combinations.\n";
}

void check_canyon(const Presentation::EnemyAircraftAssets& catalog,
        std::span<const Presentation::SpriteArtSelection> art) {
    using namespace Presentation;
    // Stage 17 right column and Stage 8 column crossing both edges.
    const auto check=[&](std::array<uint16_t,8> words,int x,int left,int bottom){
        constexpr unsigned frame=0x1d270;
        const auto lookup=[&](unsigned id,int origin){
            return catalog.match(words,0,223,x,art,SpriteOwner::object,id,{},false,left,origin);
        };
        const auto column=lookup(frame,bottom);
        require(column && column->x==left && column->y==bottom-int(column->height)+1 &&
            column->flip_x==!(words[4]&0x4000) && column->top==0 && column->bottom==223,
            "Oversized canyon column lost its origin, mirror or HD registration");
        require(!lookup(frame+16,bottom) && !lookup(frame,INT32_MIN),
            "Canyon crop matched without exact frame and projection");
        ++words[1];
        require(!lookup(frame,bottom),"Canyon crop accepted a different source word");
    };
    check({0x0de1,0xe9ff,0xebba,0x110e,0x310e,0xe1,0x6e,0},252,252,276);
    check({0x0de3,0xe861,0xea78,0x108b,0x308b,0xe3,0x6d,0},-70,-270,462);
    const std::array<uint16_t,8> wall{0x0f72,0x50a7,0x3e8f,0x12bb,0xa2bb,0x19,0x4b,0};
    const auto edge=catalog.match(wall,0,223,-47,art,SpriteOwner::object,0x1da00,{},false,-215);
    require(edge && edge->x==-215 && edge->flip_x,"Reduced stone wall lost its clipped source words");
}

void check_player_shadow(){
    using Point=std::array<int,2>;
    using Detail=Presentation::EnvironmentDetail;
    const Point jet{182,92};
    require(Detail::project_shadow({135,178},jet,0,128,80*128,15)==Point{182,178},
        "Level shadow lost aircraft alignment or native depth");
    require(Detail::project_shadow({135,178},{},0,128,80*128,15)==Point{135,178},
        "Missing aircraft should retain the grounded marker");
    for(int sign:{-1,1})for(int span:{9,15,31}){
        const int nx=sign*111,ny=64;
        const int edge=nx*jet[0]+ny*jet[1]+128*22;
        const auto p=Detail::project_shadow({182-sign*48,90},jet,nx,ny,edge,span);
        const int dx=p[0]-jet[0],dy=p[1]-jet[1];
        require(std::abs(ny*dx-nx*dy)<128,"Shadow slid sideways during a steep bank");
        require(nx*p[0]+ny*p[1]>edge+128*span && nx*dx+ny*dy>=128*(33+span),
            "Shadow touched the sky or overlapped the aircraft");
    }
}

void check_water_layers(const Roms& rom){
    using Sky=Presentation::LivingSkies;
    Presentation::WideScene scene(rom,398);
    auto art=std::make_unique<Presentation::EnvironmentArt>();
    art->ground.values.fill(128);
    auto clip=std::make_unique<Presentation::SceneClip>();
    clip->display=true;clip->bottom=223;clip->mode=0x10;clip->road_control=4;
    clip->sprites[16]=0x80;
    uint64_t frame=0;
    for(unsigned root=0x15f60;root<=0x16140;root+=0x50){
        const std::array<Presentation::SpriteArtSelection,1> water{{{root,{}}}};
        scene.enemy_aircraft(water);
        for(unsigned lod=0;lod<5;++lod){
            copy_descriptor(*clip,0,descriptor(rom,root+16*lod,lod%2,false,false,false));
            for(unsigned flags:{0u,unsigned(Sky::waves),unsigned(Sky::reflections)}){
                scene.environment_detail(true,false,art.get(),{flags,Sky::sunset});
                clip->ns=++frame;
                scene.render({clip.get(),1},frame,false);
                const auto view=scene.view().enemies;
                require(view.draws.size()==1 && !view.draws.front().sea_surface,"Missing fallback sea surface pose");
                if(!flags)require(view.row_tints.empty(),"Disabled water retained row shading");
                else require(view.draws.front().row_tint_offset==0 &&
                    view.row_tints.size()==view.draws.front().bottom-view.draws.front().top+1 &&
                    std::ranges::any_of(view.row_tints,[](auto tint){return tint!=0xffffff;}),
                    "Water layer did not reach the HD surface");
            }
        }
    }
    // The horizon selects the continuous surface only in a sea scene.
    // Retain the original masks and fall back when the horizon is absent.
    clip->palette.fill(0x0f21);
    clip->palette[0xe8d]=0x7fff;
    clip->sprites[32]=0x80;
    for(unsigned angle:{0u,10u,55u}){
        const unsigned address=0x11000+angle*4;
        const unsigned horizon=((word(rom.maincpu,address)<<16)|word(rom.maincpu,address+2))&0xffffff;
        copy_descriptor(*clip,0,descriptor(rom,horizon,false,false,false,false,0xe8));
        for(unsigned root=0x15f60;root<=0x16140;root+=0x50){
            const std::array<Presentation::SpriteArtSelection,1> water{{{root,{}}}};
            scene.enemy_aircraft(water);
            for(unsigned lod=0;lod<5;++lod){
                copy_descriptor(*clip,1,descriptor(rom,root+lod*16,lod%2,false,false,false));
                scene.environment_detail(true,false,art.get(),{Sky::waves});
                clip->ns=++frame;
                scene.render({clip.get(),1},frame,false);
                const auto view=scene.view().enemies;
                require(view.draws.size()==1 && view.draws.front().sea_surface &&
                    !view.visibility.empty() && view.row_tints.empty(),"HD ocean lost its surface mask");
            }
        }
        if(!angle){
            // The level cell has its pen 13/14 transition at row 26.
            // Intermediate samples must bridge the live white rim and blue fill.
            const auto view=scene.view();
            const auto red=[&](int y){return (view.sprites[(24+y)*398+39+42+16]>>16)&255;};
            require(red(24)>red(25) && red(25)>red(26) && red(26)>red(27),
                "Horizon did not soften the native pen boundary");
            // A fixed view without ripple animation must still fly over
            // the water. Redisplaying the same board frame cannot scroll it.
            scene.environment_detail(true,false,art.get());
            clip->airspeed=510;
            const auto water_row=[&](){
                const auto row=scene.view().background.subspan(150*398,398);
                return std::vector<uint32_t>(row.begin(),row.end());
            };
            scene.render({clip.get(),1},++frame,false);
            const auto first=water_row();
            scene.render({clip.get(),1},frame,false);
            require(first==water_row(),"Repeated display advanced water travel");
            scene.render({clip.get(),1},++frame,false);
            require(first!=water_row(),"Forward flight froze when ripples were disabled");
            clip->airspeed=0;
            const auto stopped=water_row();
            scene.render({clip.get(),1},++frame,false);
            require(stopped==water_row(),"Stopped plane kept scrolling the sea");
            clip->stage=21;
            scene.render({clip.get(),1},++frame,false);
            require(water_row()!=stopped,"Stage 22 retained the tropical sea");
            // Changing settings resets travel. Compare both views from
            // the same distance with the aircraft stopped.
            scene.reset();
            scene.render({clip.get(),1},++frame,false);
            const auto rough=water_row();
            scene.environment_detail(true,false,art.get(),{0,Sky::original,Sky::rough});
            clip->stage=0;
            scene.render({clip.get(),1},++frame,false);
            require(rough==water_row(),"Explicit sea selection ignored");

            // A beach keeps the land fill outside the decoded water footprint.
            const std::array<Presentation::SpriteArtSelection,1> beach{{{0x15f60,{}}}};
            scene.enemy_aircraft(beach);
            clip->palette[0xe8e]=0x012f;
            auto patch=descriptor(rom,0x15f60,false,false);
            patch[0]+=96;
            copy_descriptor(*clip,1,patch);
            clip->ns=++frame;
            scene.render({clip.get(),1},frame,false);
            require(scene.view().enemies.draws.front().sea_surface,"Shore reverted to separate wave sprites");
            const auto beach_row=water_row();
            clip->sprites[16]=0x80;
            clip->ns=++frame;
            scene.render({clip.get(),1},frame,false);
            const auto dry=water_row();
            require(beach_row!=dry && std::equal(dry.begin()+230,dry.end(),beach_row.begin()+230),
                "Shore disappeared or flooded the land");
            clip->palette[0xe8e]=0x0f21;
        }
    }
    scene.environment_detail(false,false);
    clip->ns=++frame;
    scene.render({clip.get(),1},frame,false);
    require(!scene.view().enemies.draws.front().sea_surface,"Disabled horizon suppressed wave sprites");

}

void check_scenery_cloud_opacity(const Roms& rom) {
    Presentation::WideScene scene(rom,398);
    const std::array<Presentation::SpriteArtSelection,3> clouds{{{0x16500,{}},{0x16550,{}},{0x165a0,{}}}};
    scene.enemy_aircraft(clouds);
    auto clip=std::make_unique<Presentation::SceneClip>();
    clip->display=true;clip->top=0;clip->bottom=223;
    clip->palette.fill(0x7777);
    clip->sprites[16]=0x80;
    uint64_t frame=0;
    for(const auto& cloud:clouds)for(unsigned opacity:{255u,Presentation::cloud_opacity}){
        const unsigned flags=opacity==255?0u:1u<<unsigned(Presentation::Effect::cloud);
        scene.player_aircraft(false,flags);
        copy_descriptor(*clip,0,descriptor(rom,cloud.root,false,false,false,false,0x0a));
        clip->ns=++frame;
        scene.render({clip.get(),1},frame,false);
        const auto draws=scene.view().enemies.draws;
        require(draws.size()==1 && draws.front().opacity==opacity,
            "HD cloud bank does not follow the transparency setting");
    }
}

void check_arcade_overlays(SDL_Renderer* renderer,SDL_Surface* screen,const Roms& rom,
        const Presentation::EnemyAircraftAssets& catalog) {
    using namespace Presentation;
    Frontend::NativePlayerAircraft pack(renderer);
    const std::vector<std::filesystem::path> manifests(std::begin(Frontend::hd_arcade_overlay_manifests),
        std::end(Frontend::hd_arcade_overlay_manifests));
    if(!pack.load_packs(manifests,&catalog))throw std::runtime_error(pack.load_error());
    require(pack.poses().size()==123,"Incomplete arcade overlay pack");
    check_textures(renderer,screen,pack,rom,catalog);
    WideScene scene(rom,398);
    scene.enemy_aircraft(pack.supported_art());
    auto clip=std::make_unique<SceneClip>();
    clip->display=true;clip->top=0;clip->bottom=223;
    clip->sprites[16]=0x80;
    copy_descriptor(*clip,0,descriptor(rom,0x1ea10,false,false,false,false,0xf4));
    clip->sprite_identity[0].frame=0x1ea10;
    std::fill_n(clip->palette.begin()+0xf41,13,0x000f);
    clip->ns=1;scene.render({clip.get(),1},1,false);
    const auto a=scene.view().enemies;
    require(a.draws.size()==1 && a.row_tints.size()==35,"Game Over did not supply a tint for each visible row");
    const uint32_t red=a.row_tints.front();
    require((red&0xff0000)!=0 && (red&0xffff)==0,"Game Over missed the live red palette");
    std::fill_n(clip->palette.begin()+0xf41,13,0x0f00);
    clip->ns=2;scene.render({clip.get(),1},2,false);
    const auto b=scene.view().enemies;
    require(b.row_tints.size()==35 && (b.row_tints.front()&255)!=0 && (b.row_tints.front()&0xffff00)==0,
        "Game Over did not follow the next palette write");
    constexpr unsigned title=0x1db40, palette=0x47;
    const auto title_words=descriptor(rom,title,false,false,false,false,palette);
    require(!catalog.match(title_words,0,223,INT32_MIN,pack.supported_art()),
        "Attract art matched without a published frame identity");
    copy_descriptor(*clip,0,title_words);
    clip->sprite_identity[0].frame=title;
    std::fill_n(clip->palette.begin()+palette*16+1,14,0x00f0);
    clip->ns=3;scene.render({clip.get(),1},3,false);
    const auto c=scene.view().enemies;
    require(c.draws.size()==1 && c.draws[0].frame_address==title && c.row_tints.size()==48 &&
        (c.row_tints.front()&0xff00)!=0 && (c.row_tints.front()&0xff00ff)==0,
        "Title letter did not sample its live palette bank");
    std::cout<<"Arcade overlays: 123 ROM frames, HD texture draws and live palette changes passed.\n";
}
} // namespace

int main() try {
    Roms rom;
    require(rom.load_aburner2(),"real ROM set is required");
    check_surface_bands(rom);
    const Presentation::EnemyAircraftAssets catalog(
        std::span(rom.maincpu.rom,rom.maincpu.length),std::span(rom.subcpu.rom,rom.subcpu.length));
    require(SDL_Init(SDL_INIT_VIDEO),SDL_GetError());
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> screen(
        SDL_CreateSurface(796,448,SDL_PIXELFORMAT_ARGB8888),SDL_DestroySurface);
    require(bool(screen),SDL_GetError());
    std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(screen.get()),SDL_DestroyRenderer);
    require(bool(renderer),SDL_GetError());
    require(!catalog.contains(0x1e7e0,0x1e5b0),"neighboring aircraft admitted as head-on art");
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft",35,0x11530);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/head-on-v1/head-on.aircraft",7,0x1e7e0);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/sub-01e5b0-v1/enemy.aircraft",7,0x01e5b0);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/sub-018af0-v1/enemy.aircraft",16,0x018af0);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/sub-019a40-v1/enemy.aircraft",21,0x019a40);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/sub-019cc0-v1/enemy.aircraft",21,0x019cc0);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        "assets/enemy-aircraft/helicopter-v1/helicopter.aircraft",20,0x18000);
    check_pack(renderer.get(),screen.get(),rom,catalog,
        Frontend::hd_ground_manifest,11,0x1d310);
    Frontend::NativePlayerAircraft combined(renderer.get());
    check_projectiles(renderer.get(),rom,catalog);
    check_rearm(renderer.get(),screen.get(),rom,catalog);
    check_ground_service(renderer.get(),screen.get(),rom,catalog);
    constexpr std::array<unsigned,8> scenery_counts{26,17,28,30,30,15,15,16};
    constexpr std::array<unsigned,8> scenery_examples{0x140f0,0x1daa0,0x127d0,0x14500,0x157c0,0x14000,0x1d960,0x15f60};
    static_assert(scenery_counts.size()==std::size(Frontend::hd_scenery_manifests));
    for(size_t i=0;i<scenery_counts.size();++i)
        check_pack(renderer.get(),screen.get(),rom,catalog,Frontend::hd_scenery_manifests[i],
            scenery_counts[i],scenery_examples[i]);
    check_player_shadow();
    check_water_layers(rom);
    check_scenery_cloud_opacity(rom);
    check_vulcan_and_targeting(renderer.get(),screen.get(),rom,catalog);
    check_arcade_overlays(renderer.get(),screen.get(),rom,catalog);
    std::vector<std::filesystem::path> manifests{
        "assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft",Frontend::hd_ground_manifest,
        Frontend::hd_missiles_manifest,Frontend::hd_explosions_manifest,
        Frontend::hd_tanker_manifest,Frontend::hd_carrier_manifest,Frontend::hd_ground_service_manifest};
    for(const auto* path:Frontend::hd_scenery_manifests)manifests.emplace_back(path);
    for(const auto* path:Frontend::hd_afterburner_manifests)manifests.emplace_back(path);
    for(const auto* path:Frontend::hd_vulcan_manifests)manifests.emplace_back(path);
    for(const auto* path:Frontend::hd_radar_manifests)manifests.emplace_back(path);
    manifests.emplace_back(Frontend::hd_target_lock_manifest);
    if(!combined.load_packs(manifests,&catalog))throw std::runtime_error(combined.load_error());
    require(combined.supported_roots().size()==447 && combined.supported_art().size()==472,"combined pack lost registered roots");
    const std::vector<std::filesystem::path> damage_paths(std::begin(Frontend::hd_player_damage_manifests),
        std::end(Frontend::hd_player_damage_manifests));
    manifests.insert(manifests.end(),std::begin(Frontend::hd_arcade_overlay_manifests),
        std::end(Frontend::hd_arcade_overlay_manifests));
    if(!combined.load_packs(manifests,&catalog,damage_paths))throw std::runtime_error(combined.load_error());
    require(combined.supported_art().size()==880,"All scene packs did not coexist");
    check_player_damage(rom,catalog,combined.supported_art());
    check_canyon(catalog,combined.supported_art());
    const auto mapping=Frontend::SpritePack::read("hd");
    Frontend::Settings selected;
    mapping.select(selected,"hd");
    std::vector<std::filesystem::path> scene,damage;
    mapping.scene_paths(selected,"","",scene,damage);
    if(!combined.load_packs(scene,&catalog,damage))throw std::runtime_error(combined.load_error());
    require(!combined.mirror_bytes(),"Mirrors must not be allocated at pack load");
    require(combined.supported_art().size()==972 && combined.supported_roots().size()==940,
        "HD Complete lost a family, palette or damage registration");
    std::cout<<"HD Complete loaded all seven enemy families and 972 scene registrations.\n";
    // Advanced stages a new renderer while the accepted one is still live.
    // Remove an interior group, then restore it and check registration order.
    Frontend::NativePlayerAircraft edited(renderer.get());
    selected.enemy_mask&=~(1u<<7);
    scene.clear();damage.clear();
    mapping.scene_paths(selected,"","",scene,damage);
    require(edited.load_packs(scene,&catalog,damage,&combined),"Could not disable helicopters");
    require(edited.supported_art().size()==952 && combined.supported_art().size()==972,
        "Advanced edit changed the active pack or lost unrelated frames");
    scene.push_back(scene.front());
    require(!edited.load_packs(scene,&catalog,damage,&combined) && edited.supported_art().size()==952,
        "Cached duplicate manifest bypassed validation or damaged the prior selection");
    mapping.select(selected,"hd");
    scene.clear();damage.clear();
    mapping.scene_paths(selected,"","",scene,damage);
    Frontend::NativePlayerAircraft restored(renderer.get());
    require(restored.load_packs(scene,&catalog,damage,&edited) &&
        std::ranges::equal(restored.supported_art(),combined.supported_art()),
        "Restoring helicopters changed other HD registrations");
    // Draw a retained family after releasing all previous upload owners.
    Frontend::NativePlayerAircraft retained(renderer.get());
    const std::array jets{mapping.first("sub-011530")};
    require(retained.load_packs(jets,&catalog,{},&restored),"Could not isolate the retained jets");
    for(auto* prior:{&combined,&edited,&restored})require(prior->load_packs({},&catalog),"Could not clear old art");
    check_textures(renderer.get(),screen.get(),retained,rom,catalog);
    require(retained.mirror_bytes()>0 && retained.mirror_bytes()<=64*1024*1024,"Software reflection cache budget");
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
