#pragma once
#include "hwvideo/scene_snapshot.hpp"
#include "hwvideo/ground_horizon.hpp"
#include "hwvideo/environment_detail.hpp"
#include "hwvideo/flight_motion.hpp"
#include "hwvideo/hud_scene.hpp"
#include "hwvideo/attract_scoreboard.hpp"
#include "hwvideo/player_aircraft.hpp"
#include "hwvideo/aircraft_exhaust.hpp"
#include "hwvideo/enemy_aircraft.hpp"
#include "hwvideo/hwroad.hpp"
#include "hwvideo/hwpalette.hpp"
#include "hwvideo/screen.hpp"
#include "roms.hpp"
#include <algorithm>
#include <chrono>
#include <functional>
#include <vector>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif

namespace Presentation {
// Separate read-only presentation renderer. Never invokes HWSprites or changes
// native buffers/feedback. The original scene remains the gameplay owner.
class WideScene {
public:
    struct View {
        unsigned width{},height=224,origin{};
        std::span<const uint32_t> background,sprites,heads;
        std::span<const uint8_t> protection;
        std::span<const Fragment> fragments;
        bool ready{};std::span<const uint16_t> ground_indices;
        HudScene hud;
        PlayerAircraftScene player;
        FlightPose flight;
        std::span<const uint32_t> original_aircraft;
        std::span<const uint32_t> attached_exhaust;
        bool exhaust_aligned{};
        PlayerAircraftScene enemies,hd_exhaust;
        std::span<const ScoreboardDraw> scoreboard;
        std::span<const uint32_t> player_effects;
        PlayerAircraftScene enemies_above_player;
    };
    explicit WideScene(const Roms& rom,unsigned width=398):w(width),margin((width-320)/2),
        road(0x1700,0x1720,0x1780,-166),palette(8192),
        assets(std::span(rom.maincpu.rom,rom.maincpu.length),std::span(rom.subcpu.rom,rom.subcpu.length)),
        player_assets(std::span(rom.maincpu.rom,rom.maincpu.length),std::span(rom.subcpu.rom,rom.subcpu.length)),
        enemy_assets(std::span(rom.maincpu.rom,rom.maincpu.length),std::span(rom.subcpu.rom,rom.subcpu.length)),
        ground(std::span(rom.maincpu.rom,rom.maincpu.length),std::span(rom.subcpu.rom,rom.subcpu.length)),
        sprite_rom(rom.sprites.rom,rom.sprites.length) {
        if(w<320 || w>640 || w%2)throw std::invalid_argument("Unsupported wide scene width");
        road.init(rom.road.rom,rom.road.length);tiles.init_gfx(rom.tiles.rom,rom.tiles.length);reset();
    }
    void reset(){
        ground_indices.assign(w*224,0);indices.assign(w*224,0);priority.assign(w*224,0);raw.assign(w*224,0xffff);
        background.assign(w*224,0xff000000);sprites.assign(w*224,0);protection.assign(w*224,0);
        for(auto& r:row_fragments)r.clear();row_heads.assign(w*224,UINT32_MAX);heads.assign(w*224,UINT32_MAX);seen.fill(false);
        fragments.clear();hud_clips.clear();hud_raw.clear();hud_occlusion_pixels.clear();
        player_draws.clear();player_visibility.clear();clear_enemies();player_bank.clear();
        player_effect_pixels.clear();player_effect_heads.clear();
        reset_motion();
        scoreboard.clear();
        ocean_travel={};
        last_frame=0;last_ns=0;loaded_tile_gen=loaded_palette_gen=0;ready=false;primary_frame_open=false;
    }
    void flight_motion(bool enabled){
        if(motion_enabled!=enabled){motion_enabled=enabled;reset();}
    }
    void arcade_text_overlays(const std::bitset<512>& art){
        if(art!=arcade_text_art){arcade_text_art=art;reset();}
    }
    void arcade_scoreboard(const std::bitset<512>& art){
        if(scoreboard.configure(art))reset();
    }
    void gameplay_hud(const std::bitset<512>& art){
        if(art!=gameplay_hud_art){gameplay_hud_art=art;reset();}
    }
    void environment_detail(bool horizon,bool shadows,const EnvironmentArt* art=nullptr,LivingSkies options={}){
        if(horizon!=detailed_horizon || shadows!=detailed_shadows || art!=environment_art || skies!=options){
            skies=options;
            detailed_horizon=horizon;
            detailed_shadows=shadows;
            environment_art=art;
            reset();
        }
    }
    void cast_shadow_art(const ShadowArt* art){
        if(art!=shadow_art){shadow_art=art;reset();}
    }
    void aircraft_exhaust(std::function<std::optional<AircraftExhaust>(const PlayerAircraftDraw&)> lookup){
        exhaust_lookup=std::move(lookup);
    }
    void player_aircraft(bool enabled,unsigned translucent_effects=0,
            std::span<const unsigned> supported_roots={}){
        if(enabled!=player_enabled || translucent_effects!=player_translucent_effects ||
                !std::equal(supported_roots.begin(),supported_roots.end(),player_supported_roots.begin(),player_supported_roots.end())){
            player_enabled=enabled;player_translucent_effects=translucent_effects;
            player_supported_roots.assign(supported_roots.begin(),supported_roots.end());reset();
        }
    }
    void enemy_aircraft(std::span<const SpriteArtSelection> selections){
        if(!std::equal(selections.begin(),selections.end(),enemy_selections.begin(),enemy_selections.end())){
            enemy_selections.assign(selections.begin(),selections.end());
            hd_exhaust_enabled=std::any_of(selections.begin(),selections.end(),[](const auto& entry){
                return entry.palette==0x80 && entry.attachment.has_value();
            });
            reset();
        }
    }
    void render(std::span<const SceneClip> clips,uint64_t frame,bool corrected_ground,bool extend_visibility=true,bool original_hud=true,bool keyed_sky=false){
        if(clips.empty())return;
        if(primary_frame_open)throw std::logic_error("Primary frame has not completed");
        if(frame<last_frame || original_hud!=last_original_hud)reset();
        if(frame==last_frame)return;
        advance_ocean(frame,clips.front());
        last_frame=frame;last_original_hud=original_hud;hud_clips.clear();player_draws.clear();player_visibility.clear();clear_enemies();
        begin_layers(original_hud);
        const SceneClip* prev=nullptr;
        for(const auto& c:clips){
            if(c.top>c.bottom || c.bottom>=224 || c.ns<last_ns)throw std::invalid_argument("Unordered wide scene clips");
            last_ns=c.ns;draw(c,corrected_ground,extend_visibility,original_hud,prev,nullptr,keyed_sky);
            if(c.display)prev=&c;
        }
        ready=std::all_of(seen.begin(),seen.end(),[](bool x){return x;});flatten();
    }
    // Live underlay consumer. Attract mode can redraw the tile planes to
    // separate the HD scoreboard from its native road and sprite underlay.
    void render_primary_clip(const SceneClip& c,uint64_t frame,const Screen::ViewportLayers& primary,
                             bool corrected_ground,bool extend_visibility=true,bool original_hud=true,bool keyed_sky=false){
        if(primary.width()!=w)throw std::invalid_argument("Primary scene width mismatch");
        if(c.top>c.bottom || c.bottom>=224)throw std::invalid_argument("Invalid primary scene clip");
        const unsigned options=unsigned(corrected_ground)|(unsigned(extend_visibility)<<1)|(unsigned(original_hud)<<2);
        if(primary_frame_open){
            if(frame!=last_frame || options!=primary_options)throw std::logic_error("Primary frame options changed before completion");
        }else{
            if(frame<last_frame || original_hud!=last_original_hud)reset();
            if(frame==last_frame)throw std::logic_error("Primary frame already completed");
            advance_ocean(frame,c);
            last_frame=frame;last_original_hud=original_hud;primary_options=options;primary_frame_open=true;
            hud_clips.clear();player_draws.clear();player_visibility.clear();clear_enemies();ready=false;
            begin_layers(original_hud);
        }
        if(c.ns<last_ns)throw std::invalid_argument("Unordered primary scene clips");
        last_ns=c.ns;draw(c,corrected_ground,extend_visibility,original_hud,nullptr,&primary,keyed_sky);
    }
    void finish_primary_frame(uint64_t frame){
        if(!primary_frame_open)return;
        if(frame!=last_frame)throw std::logic_error("Primary frame completion mismatch");
        ready=std::all_of(seen.begin(),seen.end(),[](bool x){return x;});flatten();primary_frame_open=false;
    }
    View view()const{
        FlightPose flight{camera,aircraft};
        if(motion_blocked)flight.aircraft.present=false;
        return {w,224,margin,background,sprites,heads,protection,fragments,ready,ground_indices,
            {hud_clips,hud_occlusion_pixels},{player_draws,player_visibility},flight,original_aircraft,attached_exhaust,exhaust_aligned,
            {enemy_draws,enemy_visibility,enemy_row_tints},{exhaust_draws,enemy_visibility},scoreboard.view(),
            player_effect_pixels,{above_player_draws,enemy_visibility,enemy_row_tints}};
    }
    void profile_scene(bool enabled){profile_enabled=enabled;}
    const std::array<double,4>& profile_counters()const{return profile_costs;}
private:
    using ProfileClock=std::chrono::steady_clock;
    bool profile_enabled{};std::array<double,4> profile_costs{};
    ProfileClock::time_point profile_stamp()const{return profile_enabled?ProfileClock::now():ProfileClock::time_point{};}
    void profile_charge(unsigned phase,ProfileClock::time_point& started){
        if(profile_enabled){const auto now=ProfileClock::now();profile_costs[phase]+=std::chrono::duration<double,std::milli>(now-started).count();started=now;}
    }
    unsigned w,margin;HWRoad road;HWTiles tiles;HWPalette palette;
    EffectAssets assets;PlayerAircraftAssets player_assets;EnemyAircraftAssets enemy_assets;GroundHorizon ground;std::span<const uint8_t> sprite_rom;
    std::vector<uint16_t> ground_indices,indices,raw,text_indices=std::vector<uint16_t>(320*224);
    std::vector<uint8_t> priority,protection,text_priority=std::vector<uint8_t>(320*224),projected;
    std::vector<int> anchors;
    std::vector<uint32_t> background,sprites,row_heads,heads;
    std::vector<uint32_t> palette_words=std::vector<uint32_t>(8192,0x10000),colors=std::vector<uint32_t>(16384,0xff000000);
    std::vector<Fragment> fragments;std::array<std::vector<Fragment>,224> row_fragments;
    std::vector<HudClip> hud_clips;
    std::vector<uint16_t> hud_raw;
    std::vector<uint8_t> hud_occlusion_pixels;
    std::vector<PlayerAircraftDraw> player_draws;
    std::vector<uint8_t> player_visibility,player_bank;
    std::optional<unsigned> player_slot;
    std::vector<uint32_t> player_effect_pixels,player_effect_heads;
    std::vector<unsigned> player_effect_cells;
    std::vector<SpriteArtSelection> enemy_selections;
    std::vector<PlayerAircraftDraw> enemy_draws,exhaust_draws,above_player_draws;
    std::vector<uint8_t> enemy_visibility;
    std::vector<uint32_t> enemy_row_tints;
    std::vector<int> enemy_slots,debris_slots,front_native;
    void clear_enemies(){enemy_draws.clear();exhaust_draws.clear();above_player_draws.clear();enemy_visibility.clear();enemy_row_tints.clear();}
    bool player_enabled{};
    unsigned player_translucent_effects{};
    std::vector<unsigned> player_supported_roots;
    std::function<std::optional<AircraftExhaust>(const PlayerAircraftDraw&)> exhaust_lookup;
    std::vector<SpriteShift> exhaust_shifts;
    struct AttachedFlame { size_t slot=SIZE_MAX; ExhaustPoint nozzle{}; bool reflect_x{}; JetPlume plume{}; };
    std::optional<std::array<AttachedFlame,2>> hd_attachments;
    bool hd_exhaust_enabled{};
    std::vector<uint32_t> attached_exhaust;
    bool exhaust_aligned{},exhaust_detached{};
    bool motion_enabled{},motion_blocked{};
    LivingSkies skies{};
    OceanTravel ocean_travel{};
    void advance_ocean(uint64_t frame,const SceneClip& clip){
        if(clip.mode!=0x10)ocean_travel={};
        else if(last_frame)ocean_travel.advance(frame-last_frame,clip.airspeed);
    }
    bool detailed_horizon{},detailed_shadows{};
    const EnvironmentArt* environment_art{};
    const ShadowArt* shadow_art{};
    std::vector<const ShadowMask*> shadow_masks;
    std::bitset<512> arcade_text_art,gameplay_hud_art;
    AttractScoreboard scoreboard;
    EnvironmentDetail environment;
    unsigned camera_rows{};
    CameraPose camera;
    AircraftPose aircraft;
    std::vector<uint32_t> original_aircraft;
    std::array<bool,224> seen{};uint64_t last_frame{},last_ns{},loaded_tile_gen{},loaded_palette_gen{};bool ready{};
    bool last_original_hud{true};
    bool primary_frame_open{};unsigned primary_options{};
    static uint32_t argb(RGB888 p){return 0xff000000|uint32_t(p.r)<<16|uint32_t(p.g)<<8|p.b;}
    void reset_motion(){camera={};camera_rows=0;aircraft={};motion_blocked=false;original_aircraft.clear();attached_exhaust.clear();exhaust_aligned=false;}
    void begin_layers(bool original_hud){
        player_effect_pixels.clear();
        player_effect_heads.clear();
        scoreboard.clear();
        if(!original_hud || motion_enabled || arcade_text_art.any() || gameplay_hud_art.any()){
            hud_raw.resize(320*224,0xffff);hud_occlusion_pixels.resize(320*224,2);
        }
        if(motion_enabled)reset_motion();
        exhaust_aligned=false;
    }
    void draw(const SceneClip& c,bool corrected,bool extend_visibility,bool original_hud,const SceneClip* prev,
            const Screen::ViewportLayers* primary,bool keyed_sky){
        auto phase_started=profile_stamp();
        player_slot.reset();
        player_effect_cells.clear();
        const bool bake_hud=original_hud && !motion_enabled;
        const bool hd_scoreboard=scoreboard.active(c.mode);
        projected.clear();anchors.clear();exhaust_shifts.clear();exhaust_detached=false;hd_attachments.reset();std::span<const uint8_t> bank=c.sprites;
        if(w>320&&extend_visibility&&!c.extended_sprites.empty()){
            projected.resize((c.extended_sprites.size()+1)*16);anchors.assign(c.extended_sprites.size()+1,INT32_MIN);
            for(unsigned i=0;i<c.extended_sprites.size();++i){std::copy(c.extended_sprites[i].bytes.begin(),c.extended_sprites[i].bytes.end(),projected.begin()+i*16);anchors[i]=c.extended_sprites[i].x;}
            projected[c.extended_sprites.size()*16]=0x80;bank=projected;
        }
        for(unsigned y=c.top;y<=c.bottom;++y){seen[y]=true;row_fragments[y].clear();
            std::fill(row_heads.begin()+y*w,row_heads.begin()+(y+1)*w,UINT32_MAX);}
        if(!c.display){motion_blocked|=motion_enabled;for(unsigned i=c.top*w;i<(c.bottom+1)*w;++i){background[i]=0xff000000;sprites[i]=0;protection[i]=0;}
            if(!bake_hud || arcade_text_art.any() || gameplay_hud_art.any())
                std::fill(hud_occlusion_pixels.begin()+c.top*320,hud_occlusion_pixels.begin()+(c.bottom+1)*320,2);
            profile_charge(0,phase_started);return;}
        const bool motion_clip=motion_enabled && c.mode==0x10;
        if(motion_enabled && c.bottom-c.top+1>camera_rows){
            camera_rows=c.bottom-c.top+1;
            camera={c.camera_x,-int(c.camera_y),uint8_t(c.roll),c.mode,c.stage,c.airspeed};
        }
        if(!primary && (c.tile_gen ? loaded_tile_gen!=c.tile_gen : (!prev || prev->tiles!=c.tiles))){
            for(unsigned i=0;i<c.tiles.size();++i)tiles.write_tile(i,c.tiles[i]);
            loaded_tile_gen=c.tile_gen;
        }
        for(unsigned i=0;i<c.text.size();++i)tiles.write_text(i,c.text[i]);
        tiles.load_initial_frame_registers(c.registers);
        if(c.palette_gen ? loaded_palette_gen!=c.palette_gen : (!prev || prev->palette!=c.palette)){
            for(unsigned i=0;i<c.palette.size();++i)if(palette_words[i]!=c.palette[i]){
                palette.write(i,c.palette[i]);palette_words[i]=c.palette[i];
                colors[i]=argb(palette.pen(i));colors[i+palette.num_entries()]=argb(palette.pen(i+palette.num_entries()));
            }
            loaded_palette_gen=c.palette_gen;
        }
        const auto arcade_cells=arcade_text_cells(c.text,arcade_text_art,c.mode,c.death_state,c.top,c.bottom);
        const auto gameplay_cells=gameplay_hud_cells(c.text,gameplay_hud_art,c.mode,c.top,c.bottom);
        const auto detached_cells=arcade_cells|gameplay_cells;
        if(!bake_hud || detached_cells.any()){
            auto& hud=hud_clips.emplace_back();hud.top=c.top;hud.bottom=c.bottom;
            hud.arcade_overlays=arcade_cells;
            hud.gameplay_hud=gameplay_cells;
            for(unsigned y=0;y<28;++y)std::copy_n(c.text.begin()+y*64+24,40,hud.entries.begin()+y*40);
            for(unsigned i=0;i<64;++i){hud.colors[i]=colors[0x1c00+i];hud.colors[64+i]=colors[0x1c00+i+palette.num_entries()];}
            std::span<const uint16_t> hud_words=hud_raw;
            const auto native_words=primary?primary->native_sprite_words():std::span<const uint16_t>{};
            if(native_words.size()==320*224)hud_words=native_words;
            else {
                // The snapshot reference still decodes the original bank.
                // Live clips reuse the hardware scaler's native raster rather
                // than decoding the same sprites a third time for HUD ownership.
                std::fill(hud_raw.begin()+c.top*320,hud_raw.begin()+(c.bottom+1)*320,0xffff);
                decode(c.sprites,sprite_rom,c.top,c.bottom,assets,[&](unsigned x,unsigned y,uint16_t word,Effect){hud_raw[y*320+x]=word;});
            }
            for(unsigned y=c.top;y<=c.bottom;++y)for(unsigned x=0;x<320;++x){const unsigned i=y*320+x;
                hud_occlusion_pixels[i]=hud_occlusion(hud.entries[(y/8)*40+x/8],hud_words[i]);}
        }
        if((!primary || hd_scoreboard) && (!prev || prev->road!=c.road || prev->road_control!=c.road_control)){
            for(unsigned i=0;i<0x800;++i)road.write16(2*i,uint16_t(c.road[2*i]<<8|c.road[2*i+1]));
            road.read_road_control();road.write_road_control(c.road_control);
        }
        std::fill(raw.begin()+c.top*w,raw.begin()+(c.bottom+1)*w,0xffff);
        if(primary && !hd_scoreboard){
            std::copy(primary->indices().begin()+c.top*w,primary->indices().begin()+(c.bottom+1)*w,indices.begin()+c.top*w);
            std::copy(primary->priorities().begin()+c.top*w,primary->priorities().begin()+(c.bottom+1)*w,priority.begin()+c.top*w);
        }else{
            std::fill(priority.begin()+c.top*w,priority.begin()+(c.bottom+1)*w,0);
            road.render_background(indices.data(),w,224,c.top,c.bottom);road.render_foreground(indices.data(),w,224,c.top,c.bottom,-int(margin));
            const auto& tilemap=primary && primary->tilemap()?*primary->tilemap():tiles;
            tilemap.draw_layer(indices.data(),priority.data(),w,224,1,-1,1,c.top,c.bottom,-int(margin),
                hd_scoreboard?scoreboard.collect(1,w,c.top,c.bottom):HWTiles::TileCollector{});
            tilemap.draw_layer(indices.data(),priority.data(),w,224,0,-1,2,c.top,c.bottom,-int(margin),
                hd_scoreboard?scoreboard.collect(0,w,c.top,c.bottom):HWTiles::TileCollector{});
        }
        // Replacement HUD owns text separately; its underlay and sprite
        // decisions must not contain the old glyphs or their priority marks.
        if(bake_hud){
            std::fill(text_priority.begin()+c.top*320,text_priority.begin()+(c.bottom+1)*320,0);
            tiles.draw_text(text_indices.data(),text_priority.data(),320,224,-1,4,c.top,c.bottom);
            for(unsigned y=c.top;y<=c.bottom;++y)for(unsigned x=0;x<320;++x){unsigned a=y*320+x,b=y*w+x+margin;
                if(text_priority[a] && !detached_cells[(y/8)*40+x/8]){
                    indices[b]=text_indices[a];priority[b]|=text_priority[a];
                }}
        }
        if((player_enabled || motion_clip || !enemy_selections.empty() || hd_scoreboard) && !bake_hud){
            // Detached text is drawn later, but still retains its original
            // hardware ownership over the authored aircraft's full rectangle.
            std::fill(text_priority.begin()+c.top*320,text_priority.begin()+(c.bottom+1)*320,0);
            tiles.draw_text(text_indices.data(),text_priority.data(),320,224,-1,4,c.top,c.bottom);
        }
        profile_charge(0,phase_started);
        if(corrected)ground.apply(indices,priority,c.road,c.road_control,bank,sprite_rom,c.top,c.bottom,uint8_t(c.roll),assets,w,-int(margin),anchors,c.palette);
        profile_charge(1,phase_started);
        std::copy(indices.begin()+c.top*w,indices.begin()+(c.bottom+1)*w,ground_indices.begin()+c.top*w);
        const bool boost=full_throttle_flame(c.mode,c.throttle);
        const bool grounded_shadows=detailed_shadows && c.mode==0x10;
        std::optional<std::array<int,2>> shadow_source;
        // Resolve the whole plane before HD substitution, even when only
        // the shadow intersects this raster clip or HD aircraft are off.
        if(grounded_shadows)for(unsigned slot=0;slot<bank.size()/16;++slot){
            const auto d=sprite_words(bank,slot);
            if(d[0]&0x8000)break;
            if((d[6]&255)!=0xf2)continue;
            const auto id=anchors.empty()?c.sprite_identity[slot]:c.extended_sprites[slot].identity;
            if(player_crash_art(id.owner))continue;
            if(auto pose=player_assets.match(d,0,223,anchors.empty()?INT32_MIN:anchors[slot],{},true,id)){
                if(shadow_source){shadow_source.reset();break;}
                shadow_source=std::array{pose->x+int(pose->width)/2,pose->y+int(pose->height)/2};
            }
        }
        if(player_enabled || motion_clip)bank=replace_player(bank,c,boost,original_hud,motion_clip);
        if(exhaust_detached)attached_exhaust.resize(320*224);
        const bool hd_enemies=!enemy_selections.empty() && prepare_enemies(bank,c,bake_hud && detached_cells.none(),original_hud,boost);
        const bool horizon_detail=detailed_horizon && c.road_control==4 && (!keyed_sky || !environment_art);
        const bool surface_art=horizon_detail && c.mode==0x10 && environment_art;
        const auto identity=[&](unsigned slot){
            return anchors.empty()?c.sprite_identity[slot]:c.extended_sprites[slot].identity;
        };
        shadow_masks.clear();
        if(grounded_shadows && shadow_art){
            shadow_masks.resize(bank.size()/16,nullptr);
            for(unsigned slot=0;slot<shadow_masks.size();++slot){
                const auto words=sprite_words(bank,slot);
                if(words[0]&0x8000)break;
                const auto id=identity(slot);
                if(id.owner==SpriteOwner::player_shadow || id.owner==SpriteOwner::missile_shadow)
                    shadow_masks[slot]=shadow_art->find(id.owner,id.frame,words);
            }
        }
        environment.artwork(horizon_detail?environment_art:nullptr,surface_art?skies.for_stage(c.stage):LivingSkies{});
        if(horizon_detail || grounded_shadows)
            environment.prepare(ground,assets,bank,sprite_rom,anchors,c.top,c.bottom,w,-int(margin),
                uint8_t(c.roll),horizon_detail,grounded_shadows,[&](unsigned slot){
                    return identity(slot).owner;
                },shadow_masks,shadow_source);
        if(surface_art)environment.begin_surface(colors[0xe8d],colors[0xe8e],ocean_travel.offset());
        if(hd_enemies && surface_art){
            for(unsigned slot=0;slot<enemy_slots.size();++slot){
                const int index=enemy_slots[slot];
                if(index<0)continue;
                auto& patch=enemy_draws[index];
                if(patch.root_frame_address<0x15f60 || patch.root_frame_address>0x16140)continue;
                // Retain the original descriptor and ownership mask to
                // suppress arcade pixels, including partial raster clips.
                const auto anchor=anchors.empty()?std::span<const int>{}:std::span<const int>(anchors).subspan(slot,1);
                patch.sea_surface=environment.enable_sea(bank.subspan(slot*16,16),sprite_rom,assets,anchor);
                if(patch.sea_surface || !(skies.layers&(LivingSkies::waves|LivingSkies::reflections)))continue;
                patch.row_tint_offset=enemy_row_tints.size();
                const int center=patch.x+int(patch.width)/2;
                for(unsigned y=patch.top;y<=patch.bottom;++y)
                    enemy_row_tints.push_back(environment.wave_tint(center,int(y),last_frame));
            }
            environment.finish_shore();
        }
        decode(bank,sprite_rom,c.top,c.bottom,assets,[&](int x,unsigned y,uint16_t word,Effect kind,unsigned slot){
            const unsigned i=y*w+unsigned(x+int(margin));
            if(slot<shadow_masks.size() && shadow_masks[slot])return;
            if(hd_enemies && enemy_slots[slot]>=0){
                const auto& draw=enemy_draws[enemy_slots[slot]];
                if(y>=draw.top && y<=draw.bottom && x>=draw.mask_x && x<draw.mask_x+int(draw.mask_width) &&
                    enemy_visibility[draw.mask_offset+(y-draw.top)*draw.mask_width+x-draw.mask_x])return;
            }
            if(exhaust_detached && x>=0 && x<320){
                const unsigned native=y*320+unsigned(x);
                // Later sprite words own the same cells as in the combined
                // draw. Keep the surviving flame pixels with the HD plane.
                attached_exhaust[native]=0;
                if(kind==Effect::afterburner){
                    if((1u<<((word>>12)&3))>(priority[i]|text_priority[native]))
                        attached_exhaust[native]=colors[word&0xfff];
                    return;
                }
            }
            if(kind==Effect::afterburner&&!boost)kind=Effect::opaque;
            const bool visible=(1<<((word>>12)&3))>priority[i];
            const bool shadow=visible && (word&0x400f)==0x400a;
            const unsigned pen=!visible?indices[i]:shadow?indices[i]+palette.num_entries():word&0xfff;
            uint32_t color=colors[pen];
            if(visible && !shadow && horizon_detail){
                std::optional<uint32_t> sky;
                const unsigned native_pen=word&15;
                if(surface_art && native_pen<9 && environment.horizon_slot(slot)){
                    // Use the same row's sky pen as the road-plane correction.
                    const uint16_t sky_index=0x1720^(c.road[0xc00+2*y]&15);
                    sky=environment.surface_color(colors[sky_index],i,sky_index,0,last_frame,c.camera_x);
                }
                color=environment.horizon_color(color,slot,native_pen,x,y,sky,last_frame,c.camera_x);
            }
            if(shadow && surface_art)color=environment.surface_color(color,i,indices[i],priority[i],last_frame,c.camera_x);
            if(visible && grounded_shadows){
                const auto id=identity(slot);
                if(id.owner==SpriteOwner::missile_shadow){
                    const auto base=surface_art?environment.surface_color(colors[indices[i]],i,indices[i],priority[i],last_frame,c.camera_x):colors[indices[i]];
                    color=environment.missile_color(base,color,i);
                }
                // Sea surface patches are a sprite layer over the road fill.
                else if(!shadow && id.frame>=0x15f60 && id.frame<=0x16180)
                    color=environment.water_color(color,i);
            }
            const Fragment fragment{color,UINT32_MAX,uint32_t(!visible?Effect::background:shadow?Effect::shadow:kind),word};
            if(visible && !shadow && player_slot && slot>*player_slot && translucent(kind) && player_owns(x,y)){
                if(player_effect_heads.empty())player_effect_heads.resize(w*224,UINT32_MAX);
                if(player_effect_heads[i]==UINT32_MAX)player_effect_cells.push_back(i);
                append_fragment(row_fragments[y],player_effect_heads[i],fragment);
                // The completed world plane retains the sprites and ground
                // below the aircraft. Replay the later effect over its HD art.
            }else{
                raw[i]=word;
                append_fragment(row_fragments[y],row_heads[i],fragment);
            }
        },-int(margin),int(w-margin)-1,anchors,exhaust_shifts);
        if(hd_scoreboard)scoreboard.finish(w,c.top,c.bottom,priority,text_priority,raw,colors,palette.num_entries());
        if(!player_effect_cells.empty()){
            if(player_effect_pixels.empty())player_effect_pixels.resize(w*224);
            for(const auto i:player_effect_cells)
                player_effect_pixels[i]=foreground(row_fragments[i/w],player_effect_heads[i],
                    translucent(Effect::cloud)?cloud_opacity:255,translucent(Effect::missile_trail)?112:255,nullptr,
                    translucent(Effect::explosion)?explosion_opacity:255,translucent(Effect::afterburner)?afterburner_opacity:255);
        }
        if(hd_enemies)order_player_effects(bank,boost);
        // All sprite lists and masks are final. Each row writes only its
        // own pixels, and the clip must finish before the next raster change.
        auto compose=[&](unsigned first,unsigned end){
            for(unsigned i=first*w;i<end*w;++i){
                background[i]=colors[indices[i]];const auto word=raw[i];
                if(surface_art)background[i]=environment.surface_color(background[i],i,indices[i],priority[i],last_frame,c.camera_x);
                if(grounded_shadows)background[i]=environment.ground_color(background[i],i,indices[i],priority[i]);
                const bool visible=word!=0xffff&&(1<<((word>>12)&3))>priority[i];
                const bool shadow=visible&&(word&0x400f)==0x400a;
                protection[i]=(!visible&&priority[i])||shadow;
                sprites[i]=visible&&!shadow?
                    ((horizon_detail||grounded_shadows)?row_fragments[i/w][row_heads[i]].color:colors[word&0xfff]):0;
                if(shadow){
                    indices[i]+=palette.num_entries();
                    background[i]=(grounded_shadows||surface_art)?row_fragments[i/w][row_heads[i]].color:colors[indices[i]];
                }
                else if(visible)indices[i]=word&0xfff;
            }
        };
#ifdef __APPLE__
        const unsigned rows=c.bottom+1-c.top;
        if(surface_art && rows>=32){
            // Keep narrow raster clips serial. Split the expensive bilinear
            // surface sampling into contiguous bands with a synchronous join.
            const unsigned bands=std::min(16u,rows/8);
            auto band=[&](size_t n){
                compose(c.top+rows*n/bands,c.top+rows*(n+1)/bands);
            };
            dispatch_apply_f(bands,DISPATCH_APPLY_AUTO,&band,[](void* context,size_t n){
                (*static_cast<decltype(band)*>(context))(n);
            });
        }else
#endif
            compose(c.top,c.bottom+1);
        profile_charge(2,phase_started);
    }
    std::array<uint16_t,8> sprite_words(std::span<const uint8_t> bank,size_t slot)const{
        std::array<uint16_t,8> words{};
        for(unsigned i=0;i<words.size();++i)words[i]=uint16_t(bank[slot*16+i*2])<<8|bank[slot*16+i*2+1];
        return words;
    }
    bool translucent(Effect effect)const{return player_translucent_effects&(1u<<unsigned(effect));}
    bool hd_cloud(const SceneClip& clip,std::span<const uint8_t> bank,unsigned slot)const{
        // The third cloud family has HD opacity even where the arcade
        // effect classifier treats its native descriptor as opaque.
        const auto id=anchors.empty()?clip.sprite_identity[slot]:clip.extended_sprites[slot].identity;
        if(id.frame<0x165a0 || id.frame>0x165e0)return false;
        const auto words=sprite_words(bank,slot);
        const int anchor=anchors.empty()?INT32_MIN:anchors[slot];
        const auto draw=enemy_assets.match(words,clip.top,clip.bottom,anchor,enemy_selections,id.owner,id.frame);
        return draw && draw->root_frame_address==0x165a0;
    }
    bool player_owns(int x,unsigned y)const{
        const auto& draw=player_draws.back();
        if(y<draw.top || y>draw.bottom)return false;
        const int left=draw.mask_width?draw.mask_x:0;
        const unsigned width=draw.mask_width?draw.mask_width:320;
        if(x<left || x>=left+int(width))return false;
        return player_visibility[draw.mask_offset+(draw.mask_width?y-draw.top:y)*width+unsigned(x-left)];
    }
    void order_player_effects(std::span<const uint8_t> bank,bool boost){
        // A later HD effect must also cover the jet. Keep consecutive HD
        // sprites in slot order when moving them to the pass above it.
        bool above=!player_effect_cells.empty();
        if(player_slot && !above && player_translucent_effects){
            const auto& aircraft=player_draws.back();
            for(size_t slot=*player_slot+1;slot<enemy_slots.size();++slot){
                if(enemy_slots[slot]<0 || attached_flame(slot))continue;
                const auto& art=enemy_draws[enemy_slots[slot]];
                const auto effect=assets.identify(sprite_words(bank,slot));
                if(art.opacity<255 && (effect!=Effect::afterburner || boost) &&
                    art.top<=aircraft.bottom && art.bottom>=aircraft.top &&
                    art.mask_x<aircraft.x+int(aircraft.width) && art.mask_x+int(art.mask_width)>aircraft.x){
                    above=true;break;
                }
            }
        }
        if(above)motion_blocked=true;
        if(!above && !hd_attachments)return;
        // Slot indices point into this clip's draw list. Visit backwards so
        // erasing an entry cannot invalidate any remaining index.
        const auto first_above=above_player_draws.size(),first_exhaust=exhaust_draws.size();
        for(size_t slot=enemy_slots.size();slot-->0;){
            if(attached_flame(slot)){
                const int index=enemy_slots[slot];
                if(index>=0){exhaust_draws.push_back(enemy_draws[index]);enemy_draws.erase(enemy_draws.begin()+index);}
            }else if(above && player_slot && slot>*player_slot){
                for(int index:{debris_slots[slot],enemy_slots[slot]})if(index>=0){
                    above_player_draws.push_back(enemy_draws[index]);enemy_draws.erase(enemy_draws.begin()+index);
                }
            }
        }
        std::reverse(above_player_draws.begin()+first_above,above_player_draws.end());
        std::reverse(exhaust_draws.begin()+first_exhaust,exhaust_draws.end());
    }
    const AttachedFlame* attached_flame(size_t slot)const{
        if(hd_attachments)for(const auto& flame:*hd_attachments)if(flame.slot==slot)return &flame;
        return nullptr;
    }
    std::optional<std::array<float,2>> flame_attachment(const PlayerAircraftDraw& draw)const{
        for(const auto& art:enemy_selections)if(art.matches(draw.root_frame_address,draw.palette))
            return art.attachment;
        return {};
    }
    void overlay_palette(PlayerAircraftDraw& draw,std::span<const uint8_t> descriptor,std::span<const int> anchor) {
        // Preserve the live arcade palette sweep by reading the face pen of
        // each displayed row of this exact distance record. Letter outlines
        // stay authored, while the moving color bands follow the native cel.
        std::array<std::array<unsigned,15>,224> pens{};
        decode(descriptor,sprite_rom,draw.top,draw.bottom,assets,[&](int,unsigned y,uint16_t raw,Effect){
            ++pens[y][raw&15];
        },-int(margin),int(w-margin)-1,anchor);
        draw.row_tint_offset=enemy_row_tints.size();
        const bool mission=draw.overlay_palette==OverlayPalette::mission;
        const unsigned palette_base=unsigned(draw.palette)*16;
        unsigned pen=3;
        for(unsigned y=draw.top;y<=draw.bottom;++y){
            const auto dominant=std::max_element(pens[y].begin()+(mission?3:1),pens[y].begin()+(mission?10:14));
            if(*dominant)pen=unsigned(dominant-pens[y].begin());
            enemy_row_tints.push_back(colors[palette_base+pen]&0xffffff);
        }
    }
    bool prepare_enemies(std::span<const uint8_t> bank,const SceneClip& clip,bool bake_hud,bool original_hud,bool boost){
        const unsigned top=clip.top,bottom=clip.bottom;
        enemy_slots.assign(bank.size()/16,-1);
        debris_slots.assign(enemy_slots.size(),-1);
        const size_t first=enemy_draws.size();
        const auto append_draw=[&](PlayerAircraftDraw& draw,int left,int right){
            left=std::max(left,-int(margin));right=std::min(right,int(w-margin));
            if(left>=right)return -1;
            draw.mask_x=left;
            draw.mask_width=unsigned(right-left);
            draw.mask_offset=enemy_visibility.size();
            const int index=int(enemy_draws.size());
            enemy_draws.push_back(draw);
            enemy_visibility.resize(draw.mask_offset+(draw.bottom-draw.top+1)*draw.mask_width);
            return index;
        };
        for(unsigned slot=0;slot<enemy_slots.size();++slot){
            const auto d=sprite_words(bank,slot);
            if(d[0]&0x8000)break;
            const auto identity=anchors.empty()?clip.sprite_identity[slot]:clip.extended_sprites[slot].identity;
            const unsigned mark=1u<<((d[3]>>12)&3);
            if(!original_hud && mark>4 && identity.owner!=SpriteOwner::radar_marker)continue;
            const int anchor=anchors.empty()?INT32_MIN:anchors[slot];
            const auto shift=exhaust_shifts.empty()?SpriteShift{}:exhaust_shifts[slot];
            const auto* attached=attached_flame(slot);
            auto draw=enemy_assets.match(d,attached?0:top,attached?223:bottom,
                anchor,enemy_selections,identity.owner,identity.frame,shift,false,
                identity.uncropped_left,identity.uncropped_bottom);
            if(draw){
                if(draw->player_damage && draw->palette==0x2c)
                    draw->tint=colors[0x2ce]&0xffffff;
                if(draw->overlay_palette!=OverlayPalette::none)
                    overlay_palette(*draw,bank.subspan(slot*16,16),anchors.empty()?
                        std::span<const int>{}:std::span<const int>{anchors}.subspan(slot,1));
                // Bracket cels have one native pen. Use its live color after the
                // arcade palette has been applied, including changes mid-frame.
                if(identity.owner==SpriteOwner::target_lock && draw->palette==0xf1 && draw->frame_address!=0x1e590)
                    draw->tint=colors[0xf1c]&0xffffff;
                const auto effect=assets.identify(d);
                draw->smoke=effect==Effect::missile_trail && identity.owner==SpriteOwner::missile_trail;
                draw->blast=effect==Effect::explosion && identity.owner!=SpriteOwner::missile_shadow &&
                    identity.owner!=SpriteOwner::player_shadow && !draw->screen_space;
                // The last cloud bank uses the HD path's cloud opacity too.
                if((effect==Effect::cloud || draw->root_frame_address==0x165a0) &&
                    (player_translucent_effects & (1u<<unsigned(Effect::cloud))))draw->opacity=cloud_opacity;
                if(!draw->player_damage && (player_translucent_effects & (1u<<unsigned(effect)))){
                    if(effect==Effect::missile_trail)draw->opacity=112;
                    if(effect==Effect::explosion)draw->opacity=explosion_opacity;
                    if(effect==Effect::afterburner && boost)draw->opacity=afterburner_opacity;
                }
                int left=draw->x,right=draw->x+int(draw->width);
                if(attached){
                    const auto mouth=flame_attachment(*draw);
                    if(!mouth)continue;
                    // Reflect around the registered mouth before moving it to
                    // the nozzle. The native descriptor and its mask stay put.
                    draw->flip_x^=attached->reflect_x;
                    const float x=draw->x+(draw->flip_x?1-(*mouth)[0]:(*mouth)[0])*draw->width;
                    const float y=draw->y+(draw->flip_y?1-(*mouth)[1]:(*mouth)[1])*draw->height;
                    const int dx=std::lround(attached->nozzle.x-x),dy=std::lround(attached->nozzle.y-y);
                    draw->x+=dx;draw->y+=dy;
                    left=std::min(left,draw->x);right=std::max(right,draw->x+int(draw->width));
                    // Suppress the original pixels at the shifted native origin
                    // as well as at the authored nozzle registration.
                    int first_row=std::min(int(draw->top),int(draw->top)+dy);
                    int last_row=std::max(int(draw->bottom),int(draw->bottom)+dy);
                    if(attached->plume.phase){
                        // Extend the ownership mask to the projected tip, including
                        // partial video clips that do not intersect the stock cel.
                        draw->plume=attached->plume;
                        const auto rect=draw->plume.bounds();
                        left=std::min(left,int(std::floor(rect.left)));
                        right=std::max(right,int(std::ceil(rect.right)));
                        first_row=std::min(first_row,int(std::floor(rect.top)));
                        last_row=std::max(last_row,int(std::ceil(rect.bottom)));
                    }
                    const int clip_top=std::max(int(top),first_row);
                    const int clip_bottom=std::min(int(bottom),last_row);
                    if(clip_top>clip_bottom)continue;
                    draw->top=unsigned(clip_top);draw->bottom=unsigned(clip_bottom);
                }
                if(!attached && !draw->screen_space && !draw->player_damage &&
                   draw->overlay_palette==OverlayPalette::none &&
                   (identity.owner==SpriteOwner::object || identity.owner==SpriteOwner::missile_trail))
                    draw->motion_key=identity.motion_key;
                enemy_slots[slot]=append_draw(*draw,left,right);
            }
            if(identity.owner==SpriteOwner::player_debris){
                auto debris=enemy_assets.match(d,top,bottom,anchor,enemy_selections,
                    identity.owner,identity.frame,shift,true,identity.uncropped_left,identity.uncropped_bottom);
                if(debris)debris_slots[slot]=append_draw(*debris,debris->x,debris->x+int(debris->width));
            }
        }
        if(first==enemy_draws.size())return false;

        // Preserve the original fragment stack wherever a later native sprite
        // contributes a pixel. This includes shadows and translucent effects.
        // In the remaining cells the HD images blend in hardware slot order.
        front_native.resize(w*224);
        std::fill(front_native.begin()+top*w,front_native.begin()+(bottom+1)*w,-1);
        decode(bank,sprite_rom,top,bottom,assets,[&](int x,unsigned y,uint16_t,Effect,unsigned slot){
            if(enemy_slots[slot]<0)front_native[y*w+unsigned(x+int(margin))]=int(slot);
        },-int(margin),int(w-margin)-1,anchors,exhaust_shifts);

        const auto mask_draw=[&](const PlayerAircraftDraw& draw,unsigned slot,bool debris){
            const unsigned mark=1u<<((bank[slot*16+6]>>4)&3);
            for(unsigned y=draw.top;y<=draw.bottom;++y)for(unsigned col=0;col<draw.mask_width;++col){
                const int x=draw.mask_x+int(col);
                const unsigned i=y*w+unsigned(x+int(margin));
                const unsigned text=(!bake_hud && x>=0 && x<320)?text_priority[y*320+x]:0;
                enemy_visibility[draw.mask_offset+(y-draw.top)*draw.mask_width+col]=
                    mark>(priority[i]|text) && front_native[i]<int(slot)+int(debris);
            }
        };
        for(unsigned slot=0;slot<enemy_slots.size();++slot){
            if(debris_slots[slot]>=0)mask_draw(enemy_draws[debris_slots[slot]],slot,true);
            if(enemy_slots[slot]<0)continue;
            const auto& draw=enemy_draws[enemy_slots[slot]];
            mask_draw(draw,slot,false);
            if(attached_flame(slot))for(size_t later=slot+1;later<enemy_slots.size();++later){
                if(enemy_slots[later]<0 || attached_flame(later))continue;
                const auto& front=enemy_draws[enemy_slots[later]];
                const int left=std::max(draw.mask_x,front.mask_x);
                const int right=std::min(draw.mask_x+int(draw.mask_width),front.mask_x+int(front.mask_width));
                if(left>=right)continue;
                for(unsigned y=std::max(draw.top,front.top);y<=std::min(draw.bottom,front.bottom);++y)
                    std::fill_n(enemy_visibility.begin()+draw.mask_offset+(y-draw.top)*draw.mask_width+left-draw.mask_x,right-left,0);
            }
        }
        return true;
    }
    std::span<const uint8_t> replace_player(std::span<const uint8_t> bank,const SceneClip& clip,bool boost,bool original_hud,bool motion_clip){
        const unsigned top=clip.top,bottom=clip.bottom;
        const bool flight=clip.mode==0x10;
        std::optional<PlayerAircraftDraw> candidate;unsigned selected=0,priority_mark=0;
        bool recovery_selected=false;
        // A flame can cross a partial clip below the airframe. Resolve the
        // nozzle against the complete descriptor, then clip both draws.
        const bool resolve_attachment=player_enabled && flight && hd_exhaust_enabled;
        for(unsigned slot=0;slot<bank.size()/16;++slot){
            const auto d=sprite_words(bank,slot);
            if(d[0]&0x8000)break;
            const int anchor=anchors.empty()?INT32_MIN:anchors[slot];
            const auto identity=anchors.empty()?clip.sprite_identity[slot]:clip.extended_sprites[slot].identity;
            if(identity.owner==SpriteOwner::player_damage &&
                std::any_of(enemy_selections.begin(),enemy_selections.end(),[&](const auto& art){
                    return art.matches(identity.frame,d[6]&255,true);
                }))continue;
            auto draw=player_enabled?player_assets.match(d,resolve_attachment?0:top,
                resolve_attachment?223:bottom,anchor,player_supported_roots,false,identity):std::nullopt;
            if(motion_clip && !draw)draw=player_assets.match(d,top,bottom,anchor,{},true,identity);
            if(!draw)continue;
            // Reused/ambiguous descriptors are kept native until their object
            // ownership is independently established.
            if(candidate){motion_blocked|=motion_clip;return bank;}
            candidate=draw;selected=slot;priority_mark=1u<<((d[3]>>12)&3);
            recovery_selected=identity.owner==SpriteOwner::player_recovery;
        }
        if(!candidate)return bank;
        const auto fallback=[&]{motion_blocked|=motion_clip;exhaust_shifts.clear();exhaust_detached=false;hd_attachments.reset();return bank;};
        const bool authored=player_enabled && (player_supported_roots.empty()?candidate->root_frame_address==0x100a0:
            std::find(player_supported_roots.begin(),player_supported_roots.end(),candidate->root_frame_address)!=player_supported_roots.end());
        // Detached HUD alpha ownership is based on the original aircraft and
        // glyphs. Authored glyphs may fill even a blank native cell, so a
        // priority-3 aircraft cannot safely change either silhouette here.
        // Lower aircraft priorities remain below both text categories.
        if(!original_hud && priority_mark>4)return fallback();
        auto draw=*candidate;
        const bool crosses_edge=draw.x<0 || draw.x+int(draw.width)>320;
        const bool wide_mask=authored && recovery_selected && crosses_edge;
        if(crosses_edge && !wide_mask)return fallback();
        const int left=std::max(wide_mask?-int(margin):0,draw.x);
        const int right=std::min(wide_mask?int(w-margin):320,draw.x+int(draw.width));
        if(left>=right)return fallback();
        // Recovery can publish flames again before the flight pose takes over.
        if(authored && flight && (!recovery_selected || hd_exhaust_enabled) && exhaust_lookup){
            if(const auto nozzles=exhaust_lookup(draw)){
                std::array<size_t,2> slots{};
                bool inside_native=false;
                const auto aligned=align_aircraft_exhaust(bank,sprite_rom,assets,anchors,*nozzles,exhaust_shifts,slots,inside_native,hd_exhaust_enabled);
                const bool use_selector=aligned==ExhaustAlignment::needs_selector;
                const bool stale_pair=use_selector && slots[1]!=SIZE_MAX;
                if((aligned==ExhaustAlignment::aligned || use_selector) && hd_exhaust_enabled &&
                    slots[0]>selected && slots[1]>selected){
                    // In the steep top views the HD fuselage runs from lower
                    // left to upper right. The stock downward plume textures
                    // lean the other way, across the second engine.
                    const auto root=draw.root_frame_address;
                    const bool reflect=root==0x10550 || root==0x106e0 || root==0x105a0 || root==0x10460;
                    std::array<AttachedFlame,2> attachments{};
                    bool supported=true;
                    for(unsigned side=0;side<2;++side){
                        const auto slot=slots[side];
                        if(slot==SIZE_MAX)continue;
                        const auto words=sprite_words(bank,slot);
                        const int anchor=anchors.empty()?INT32_MIN:anchors[slot];
                        const auto shift=use_selector?SpriteShift{}:exhaust_shifts[slot];
                        const auto flame=enemy_assets.match(words,0,223,anchor,enemy_selections,
                            SpriteOwner::unknown,0,shift);
                        supported=(original_hud || ((words[3]>>12)&3)<3) &&
                            flame && flame_attachment(*flame).has_value();
                        if(!supported)break;
                        const auto nozzle=use_selector?player_assets.exhaust_side(draw,*flame):std::optional<unsigned>(side);
                        if(!nozzle){supported=false;break;}
                        if(stale_pair){
                            const auto id=anchors.empty()?clip.sprite_identity[slot]:clip.extended_sprites[slot].identity;
                            if(id.owner!=SpriteOwner::object || id.frame!=flame->frame_address ||
                               attachments[*nozzle].slot!=SIZE_MAX){supported=false;break;}
                        }
                        const auto& engine=(*nozzles)[*nozzle];
                        attachments[*nozzle]={slot,engine.art,reflect};
                        if(engine.jet.x || engine.jet.y)for(const auto& art:enemy_selections){
                            if(!art.matches(flame->root_frame_address,flame->palette))continue;
                            attachments[*nozzle].plume={engine.art,
                                {engine.art.x+engine.jet.x,engine.art.y+engine.jet.y},art.plume_phase};
                            break;
                        }
                    }
                    if(supported)hd_attachments=attachments;
                }
                if(recovery_selected && !hd_attachments)exhaust_shifts.clear();
                if(aligned==ExhaustAlignment::unmatched || (use_selector && !hd_attachments))motion_blocked|=motion_clip;
                if(!exhaust_shifts.empty() && motion_clip && !hd_attachments){
                    const bool translucent=boost&&(player_translucent_effects&(1u<<unsigned(Effect::afterburner)));
                    exhaust_detached=inside_native && !translucent && slots[0]>selected && slots[1]>selected;
                    motion_blocked|=!exhaust_detached;
                }
            }
        }
        if(draw.bottom<top || draw.top>bottom){
            if(!hd_attachments)return fallback();
            exhaust_aligned=true;
            return bank;
        }
        draw.top=std::max(draw.top,top);draw.bottom=std::min(draw.bottom,bottom);
        if(wide_mask){draw.mask_x=left;draw.mask_width=unsigned(right-left);}
        std::array<uint8_t,320*224> native_visibility{};
        std::vector<uint8_t> wide_visibility;
        std::span<uint8_t> visibility=native_visibility;
        if(wide_mask){
            wide_visibility.resize(draw.mask_width*(draw.bottom-draw.top+1));
            visibility=wide_visibility;
        }
        const auto mask_index=[&](int x,unsigned y)->size_t{
            return wide_mask?(y-draw.top)*draw.mask_width+unsigned(x-left):y*320+unsigned(x);
        };
        for(unsigned y=draw.top;y<=draw.bottom;++y)for(int x=left;x<right;++x){
            const unsigned wide=y*w+unsigned(x+int(margin));
            const unsigned text=x>=0 && x<320?text_priority[y*320+unsigned(x)]:0;
            visibility[mask_index(x,y)]=priority_mark>(priority[wide]|text);
        }
        // A translated aircraft can cross the native ownership rectangle.
        // Check its entire allowed travel before applying a fractional offset.
        const int padding=FlightPose::aircraft_margin;
        const int clear_left=left-padding,clear_right=right+padding;
        const int clear_top=draw.y-padding,clear_bottom=draw.y+int(draw.height)+padding;
        bool clear=motion_clip && !wide_mask && clear_left>=0 && clear_right<=320 &&
            clear_top>=int(top) && clear_bottom<=int(bottom)+1;
        for(int y=clear_top;clear && y<clear_bottom;++y)for(int x=clear_left;x<clear_right;++x){
            const unsigned i=y*320+x,wide=y*w+x+margin;
            if(priority_mark<=(priority[wide]|text_priority[i])){clear=false;break;}
        }
        bool unsupported_effect=false;
        unsigned effect_slot=UINT32_MAX;
        bool slot_translucent=false;
        const auto later=bank.subspan((selected+1)*16);
        if(!later.empty())decode(later,sprite_rom,top,bottom,assets,[&](int x,unsigned y,uint16_t word,Effect kind,unsigned slot){
            if(attached_flame(slot+selected+1))return;
            if(clear && x>=clear_left && x<clear_right && int(y)>=clear_top && int(y)<clear_bottom)clear=false;
            if(x<left||x>=right||y<draw.top||y>draw.bottom)return;
            const size_t i=mask_index(x,y);
            if(slot!=effect_slot){
                if(kind==Effect::afterburner&&!boost)kind=Effect::opaque;
                slot_translucent=translucent(kind) || (kind==Effect::opaque && translucent(Effect::cloud) &&
                    hd_cloud(clip,bank,slot+selected+1));
                effect_slot=slot;
            }
            const bool effect=slot_translucent && (1u<<((word>>12)&3))>priority[y*w+unsigned(x+int(margin))];
            const bool shadow=(word&0x400f)==0x400a;
            if(visibility[i] && (shadow || (!authored && effect)))unsupported_effect=true;
            if(authored && effect && !shadow)return;
            visibility[i]=0;
        },-int(margin),int(w-margin)-1,anchors.empty()?std::span<const int>{}:std::span<const int>(anchors).subspan(selected+1),
            exhaust_shifts.empty()?std::span<const SpriteShift>{}:std::span<const SpriteShift>(exhaust_shifts).subspan(selected+1));
        const bool visible_aircraft=std::any_of(visibility.begin(),visibility.end(),[](uint8_t value){return value!=0;});
        // At small LODs the paired flames can cover the entire airframe.
        // The exhaust still owns its registered positions in that frame.
        if(unsupported_effect || (!visible_aircraft && exhaust_shifts.empty() && !hd_attachments))return fallback();
        exhaust_aligned|=!exhaust_shifts.empty() || hd_attachments.has_value();
        if(motion_clip){
            const AircraftPose next{draw.x+draw.width*.5f,draw.y+draw.height*.5f,true,clear,authored};
            if(!aircraft.present)aircraft=next;
            else {
                motion_blocked|=aircraft.x!=next.x || aircraft.y!=next.y || aircraft.authored!=next.authored;
                aircraft.clear=false;
            }
        }
        if(authored){
            // Use the hull highlight from the live sequence palette.
            if(draw.palette!=0xf2)draw.tint=colors[draw.palette*16+14]&0xffffff;
            draw.boosting=boost;
            draw.mask_offset=player_visibility.size();player_draws.push_back(draw);
            player_visibility.insert(player_visibility.end(),visibility.begin(),visibility.end());
            player_slot=selected;
        } else {
            original_aircraft.resize(320*224);
            decode(bank.subspan(selected*16,16),sprite_rom,top,bottom,assets,[&](int x,unsigned y,uint16_t word,Effect){
                const unsigned i=y*320+x;
                if(visibility[i])original_aircraft[i]=colors[word&0xfff];
            });
        }
        player_bank.assign(bank.begin(),bank.end());player_bank[selected*16]|=0x40;
        return player_bank;
    }
    void flatten(){
        auto phase_started=profile_stamp();
        std::copy(row_heads.begin(),row_heads.end(),heads.begin());
        size_t total=0;for(const auto& r:row_fragments)total+=r.size();
        fragments.resize(total);
        unsigned base=0;
        for(unsigned y=0;y<224;++y){
            const auto& r=row_fragments[y];if(r.empty())continue;
            auto* dst=fragments.data()+base;const unsigned n=unsigned(r.size());
            for(unsigned j=0;j<n;++j){auto f=r[j];if(f.previous!=UINT32_MAX)f.previous+=base;dst[j]=f;}
            if(base){auto* h=heads.data()+y*w;for(unsigned x=0;x<w;++x)if(h[x]!=UINT32_MAX)h[x]+=base;}
            base+=n;
        }
        profile_charge(3,phase_started);
    }
};
}
