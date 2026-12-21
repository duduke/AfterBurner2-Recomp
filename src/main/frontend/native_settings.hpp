#pragma once
#include "hwvideo/living_skies.hpp"
#include <algorithm>
#include <iterator>
#include <cstdio>
#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace Frontend {
enum class Scaling { nearest, linear, integer, pixel_art };
enum class SpriteFilter { none, epx, scale3x, scalefx };
inline constexpr const char* sprite_filter_keys[]{"none","epx","scale3x","scalefx"};
inline constexpr const char* sprite_filter_labels[]{"OFF","EPX 2X","SCALE3X","SCALEFX 3X"};
inline constexpr int sprite_filter_count=4;
// MAME segaxbd.cpp, aburner2 IO1PORTD / SWB:4,5 and SWB:7,8.
inline constexpr uint8_t lives_bits[]{0x18,0x10,0x08,0x00};
inline constexpr uint8_t difficulty_bits[]{0x80,0xc0,0x40,0x00};
// UI splits SWB:4 (3/4 ships) and SWB:5 (Ship Increase); keep the
// combined index in preferences so earlier files preserve their exact pins.
inline constexpr const char* lives_labels[]{"3","4"};
inline constexpr const char* difficulty_labels[]{"EASY","NORMAL","HARD","HARDEST"};
enum class Stats { off, fps, detailed };
enum class Hud { original, sharp, custom };
inline constexpr const char* hud_keys[]{"original","sharp","custom"};
inline constexpr const char* hud_labels[]{"ORIGINAL","SHARP 3X","CUSTOM"};
inline constexpr unsigned hud_count=3;
enum class Crt { off, subtle, arcade, retroarch };
inline constexpr const char* crt_keys[]{"off","subtle","arcade","retroarch"};
inline constexpr const char* crt_labels[]{"OFF","SUBTLE","ARCADE","RETROARCH"};
inline constexpr unsigned crt_count=4;
enum class Viewport { original, wide16_9, wide16_10, wide21_9 };
inline constexpr const char* viewport_keys[]{"original","16:9","16:10","21:9"};
inline constexpr const char* viewport_labels[]{"ORIGINAL","16:9 PREVIEW","16:10 PREVIEW","21:9 PREVIEW"};
inline constexpr unsigned viewport_widths[]{320,398,358,522};
inline constexpr int viewport_count=4;
struct EnemySpritePack { const char* key; const char* label; const char* manifest; };
inline constexpr EnemySpritePack enemy_sprite_packs[]{
    {"original","ORIGINAL",""},
    {"sub-011530","TAIL-VIEW JETS","assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft"},
    {"sub-01e7e0","HEAD-ON JETS","assets/enemy-aircraft/head-on-v1/head-on.aircraft"},
    {"sub-01e5b0","SUB 01E5B0","assets/enemy-aircraft/sub-01e5b0-v1/enemy.aircraft"},
    {"sub-018af0","SUB 018AF0","assets/enemy-aircraft/sub-018af0-v1/enemy.aircraft"},
    {"sub-019a40","SUB 019A40","assets/enemy-aircraft/sub-019a40-v1/enemy.aircraft"},
    {"sub-019cc0","SUB 019CC0","assets/enemy-aircraft/sub-019cc0-v1/enemy.aircraft"},
    {"sub-018000","HELICOPTERS","assets/enemy-aircraft/helicopter-v1/helicopter.aircraft"},
};
inline constexpr int enemy_sprite_pack_count=sizeof(enemy_sprite_packs)/sizeof(*enemy_sprite_packs);
inline constexpr const char* hd_player_manifest="assets/player-aircraft/antigravity-f14-v1/antigravity-f14.aircraft";
inline constexpr const char* hd_arcade_overlay_manifests[]{
    "assets/projectile-effects/arcade-overlays-v1/arcade-overlays.aircraft",
    "assets/projectile-effects/arcade-overlays-v1/attract-title.aircraft",
    "assets/projectile-effects/arcade-overlays-v1/attract-demo.aircraft",
};
inline constexpr const char* hd_arcade_text_atlas="assets/projectile-effects/arcade-overlays-v1/art/arcade-text-overlay-atlas.png";
inline constexpr const char* hd_arcade_scoreboard_atlas="assets/projectile-effects/arcade-overlays-v1/art/attract-scoreboard-atlas.png";
inline constexpr const char* hd_gameplay_hud_atlas="assets/projectile-effects/gameplay-hud-v1/art/gameplay-hud-atlas.png";
inline constexpr const char* hd_radar_manifests[]{
    "assets/projectile-effects/gameplay-hud-v1/radar-marker-1d.aircraft",
    "assets/projectile-effects/gameplay-hud-v1/radar-marker-1e.aircraft",
};
inline constexpr const char* hd_scenery_manifests[]{
    "assets/scenery/antigravity-v1/foliage-a.aircraft",
    "assets/scenery/antigravity-v1/foliage-b.aircraft",
    "assets/scenery/antigravity-v1/architecture-a.aircraft",
    "assets/scenery/antigravity-v1/architecture-b.aircraft",
    "assets/scenery/antigravity-v1/architecture-c.aircraft",
    "assets/scenery/antigravity-v1/rocks.aircraft",
    "assets/scenery/antigravity-v1/terrain-props.aircraft",
    "assets/scenery/antigravity-v1/water-and-atmosphere.aircraft",
};
inline constexpr const char* hd_ground_service_manifest="assets/ground-service/antigravity-v1/ground-service.aircraft";
inline constexpr const char* hd_tanker_manifest="assets/rearm/antigravity-v1/tanker.aircraft";
inline constexpr const char* hd_carrier_manifest="assets/rearm/antigravity-v1/carrier.aircraft";
inline constexpr const char* hd_ground_manifest="assets/ground-targets/antigravity-v1/ground-targets.aircraft";
inline constexpr const char* hd_missiles_manifest="assets/projectile-effects/antigravity-v1/missiles.aircraft";
inline constexpr const char* hd_explosions_manifest="assets/projectile-effects/antigravity-v1/explosions.aircraft";
inline constexpr const char* hd_afterburner_manifests[]{
    "assets/projectile-effects/afterburner-v1/afterburner-phase-1.aircraft",
    "assets/projectile-effects/afterburner-v1/afterburner-phase-2.aircraft",
};
inline constexpr const char* hd_vulcan_manifests[]{
    "assets/projectile-effects/vulcan-targeting-v1/vulcan-player.aircraft",
    "assets/projectile-effects/vulcan-targeting-v1/vulcan-enemy.aircraft",
};
inline constexpr const char* hd_targeting_manifests[]{
    "assets/projectile-effects/vulcan-targeting-v1/targeting.aircraft",
    "assets/projectile-effects/vulcan-targeting-v1/targeting-flash.aircraft",
};
inline constexpr const char* hd_target_lock_manifest="assets/projectile-effects/vulcan-targeting-v1/target-lock.aircraft";
inline constexpr const char* hd_player_damage_manifests[]{
    "assets/projectile-effects/f14-damage-v1/damage-lod-0.aircraft",
    "assets/projectile-effects/f14-damage-v1/damage-lod-1.aircraft",
    "assets/projectile-effects/f14-damage-v1/damage-lod-2.aircraft",
    "assets/projectile-effects/f14-damage-v1/damage-lod-3.aircraft",
    "assets/projectile-effects/f14-damage-v1/damage-lod-4.aircraft",
    "assets/projectile-effects/f14-damage-v1/debris.aircraft",
};
enum class GraphicsProfile { custom, arcade, hd, smooth, ultra, deck };
inline constexpr const char* profile_labels[]{"CUSTOM","ARCADE","HD","HD SMOOTH","ULTRA","STEAM DECK"};
inline constexpr unsigned display_rates[]{0,60,90,120};
inline constexpr unsigned window_heights[]{0,800,1080,1440,2160};
struct Settings {
    GraphicsProfile profile{};
    unsigned display_hz{},window_height{};
    Scaling scaling{Scaling::nearest};
    bool fullscreen{};
    Stats stats{Stats::off};
    SpriteFilter sprites{SpriteFilter::none};
    bool hd_tanker_sprites{},hd_carrier_sprites{},hd_ground_service_sprites{},hd_scenery_sprites{};
    bool hd_player_sprite{},hd_ground_sprites{},hd_missile_sprites{},hd_explosion_sprites{},hd_afterburner_sprites{};
    bool hd_vulcan_sprites{},hd_targeting_sprites{};
    bool hd_player_damage_sprites{};
    bool hd_arcade_overlays{},hd_gameplay_hud{};
    Presentation::LivingSkies skies{};
    unsigned flight_effects{};
    bool detailed_horizon{},detailed_shadows{};
    unsigned enemy_sprite_pack{}; // Legacy single-family preference
    std::string sprite_pack;
    unsigned enemy_mask{};
    bool clouds{},trails{},explosions{},afterburner{};
    unsigned lives{},difficulty{1};
    bool ground{true};
    bool interactive_tanker{true}, interactive_runway{true};
    bool interactive_carrier{};
    Viewport viewport{Viewport::original};
    Hud hud{Hud::original};
    std::string hud_atlas;
    Crt crt{Crt::off};
    unsigned crt_scanlines{25},crt_mask{15};
    std::string shader_preset,shader_runtime;
    bool operator==(const Settings&) const = default;
};
inline bool is_wide(const Settings& s){return s.viewport!=Viewport::original;}
inline unsigned viewport_width(const Settings& s){return viewport_widths[static_cast<unsigned>(s.viewport)];}
inline std::array<uint8_t,3> dip_switches(const Settings& settings) {
    return {0xff,0xff,uint8_t((0xdd & ~0xd8) | lives_bits[settings.lives] | difficulty_bits[settings.difficulty])};
}
inline Settings load_settings(const std::string& path, bool pixel_art) {
    Settings result;Viewport explicit_viewport{};bool has_viewport=false;
    bool legacy_rearm=true, has_tanker=false, has_runway=false;
    bool has_crt_scanlines=false,has_crt_mask=false;
    std::ifstream file(path); std::string line;
    if (!std::getline(file,line) || line != "AB2SETTINGS1") return result;
    while (std::getline(file,line)) {
        for(unsigned i=0;i<crt_count;++i)if(line==std::string("crt=")+crt_keys[i])result.crt=static_cast<Crt>(i);
        const auto percent=[&](const char* key,unsigned& target,bool& present){
            const std::string_view prefix(key);
            if(!line.starts_with(prefix))return;
            unsigned value{};const char* begin=line.data()+prefix.size();const char* end=line.data()+line.size();
            const auto parsed=std::from_chars(begin,end,value);
            if(parsed.ec==std::errc{} && parsed.ptr==end && value<=100){target=value;present=true;}
        };
        percent("crt-scanlines=",result.crt_scanlines,has_crt_scanlines);
        percent("crt-mask=",result.crt_mask,has_crt_mask);
        if(line.find('\0')==std::string::npos && line.find('\r')==std::string::npos){
            if(line.starts_with("shader-preset="))result.shader_preset=line.substr(14);
            if(line.starts_with("shader-runtime="))result.shader_runtime=line.substr(15);
        }
        for(unsigned i=0;i<hud_count;++i)if(line==std::string("hud=")+hud_keys[i])result.hud=static_cast<Hud>(i);
        if(line.starts_with("hud-atlas="))result.hud_atlas=line.substr(10);
        for(int i=0;i<viewport_count;++i)if(line==std::string("viewport=")+viewport_keys[i]){
            explicit_viewport=static_cast<Viewport>(i);has_viewport=true;
        }
        for(unsigned i=0;i<4;++i) {
            if(line=="lives="+std::to_string(i)) result.lives=i;
            if(line=="difficulty="+std::to_string(i)) result.difficulty=i;
        }
        for(int i=0;i<sprite_filter_count;++i)
            if(line==std::string("sprites=")+sprite_filter_keys[i]) result.sprites=static_cast<SpriteFilter>(i);
        if(line.starts_with("sprite-pack=") && line.find_first_of("\r\n\0",0,3)==std::string::npos)
            result.sprite_pack=line.substr(12);
        if(line.starts_with("enemy-mask=")){
            unsigned mask{};
            const auto end=line.data()+line.size();
            const auto [last,error]=std::from_chars(line.data()+11,end,mask);
            if(error==std::errc{} && last==end && mask<(1u<<enemy_sprite_pack_count) && !(mask&1))result.enemy_mask=mask;
        }
        for(int i=0;i<enemy_sprite_pack_count;++i)
            if(line==std::string("enemy-sprite-pack=")+enemy_sprite_packs[i].key)result.enemy_sprite_pack=unsigned(i);
        if(line=="hd-scenery-sprites=1")result.hd_scenery_sprites=true;
        if(line=="hd-scenery-sprites=0")result.hd_scenery_sprites=false;
        if(line=="hd-ground-service-sprites=1")result.hd_ground_service_sprites=true;
        if(line=="hd-ground-service-sprites=0")result.hd_ground_service_sprites=false;
        for(unsigned hz:display_rates)if(line=="display-hz="+std::to_string(hz))result.display_hz=hz;
        for(unsigned h:window_heights)if(line=="window-height="+std::to_string(h))result.window_height=h;
        for(unsigned i=0;i<std::size(profile_labels);++i)
            if(line=="graphics-profile="+std::to_string(i))result.profile=GraphicsProfile(i);
        if(line=="hd-tanker-sprites=1")result.hd_tanker_sprites=true;
        if(line=="hd-tanker-sprites=0")result.hd_tanker_sprites=false;
        if(line=="hd-carrier-sprites=1")result.hd_carrier_sprites=true;
        if(line=="hd-carrier-sprites=0")result.hd_carrier_sprites=false;
        if(line=="hd-player-sprite=1")result.hd_player_sprite=true;
        if(line=="hd-player-sprite=0")result.hd_player_sprite=false;
        if(line=="hd-ground-sprites=1")result.hd_ground_sprites=true;
        if(line=="hd-ground-sprites=0")result.hd_ground_sprites=false;
        if(line=="hd-missile-sprites=1")result.hd_missile_sprites=true;
        if(line=="hd-missile-sprites=0")result.hd_missile_sprites=false;
        if(line=="hd-explosion-sprites=1")result.hd_explosion_sprites=true;
        if(line=="hd-explosion-sprites=0")result.hd_explosion_sprites=false;
        if(line=="hd-afterburner-sprites=1")result.hd_afterburner_sprites=true;
        if(line=="hd-afterburner-sprites=0")result.hd_afterburner_sprites=false;
        if(line=="hd-vulcan-sprites=1")result.hd_vulcan_sprites=true;
        if(line=="hd-vulcan-sprites=0")result.hd_vulcan_sprites=false;
        if(line=="hd-targeting-sprites=1")result.hd_targeting_sprites=true;
        if(line=="hd-targeting-sprites=0")result.hd_targeting_sprites=false;
        if(line=="hd-player-damage-sprites=1")result.hd_player_damage_sprites=true;
        if(line=="hd-player-damage-sprites=0")result.hd_player_damage_sprites=false;
        if(line=="hd-arcade-overlays=1")result.hd_arcade_overlays=true;
        if(line=="hd-arcade-overlays=0")result.hd_arcade_overlays=false;
        if(line=="hd-gameplay-hud=1")result.hd_gameplay_hud=true;
        if(line=="hd-gameplay-hud=0")result.hd_gameplay_hud=false;
        if(line.starts_with("flight-effects=") || line.starts_with("sky-layers=")){
            const bool flight=line.starts_with("flight-effects=");
            unsigned layers{};
            const auto end=line.data()+line.size();
            const auto [last,error]=std::from_chars(line.data()+(flight?15:11),end,layers);
            if(error==std::errc{} && last==end && layers<=31)(flight?result.flight_effects:result.skies.layers)=layers;
        }
        for(unsigned i=0;i<=Presentation::LivingSkies::night;++i)
            if(line=="sky-light="+std::to_string(i))result.skies.light=Presentation::LivingSkies::Light(i);
        for(unsigned i=0;i<=Presentation::LivingSkies::sunset_ocean;++i)
            if(line=="sea-conditions="+std::to_string(i))result.skies.sea=Presentation::LivingSkies::Sea(i);
        if(line=="detailed-horizon=1")result.detailed_horizon=true;
        if(line=="detailed-horizon=0")result.detailed_horizon=false;
        if(line=="detailed-shadows=1")result.detailed_shadows=true;
        if(line=="detailed-shadows=0")result.detailed_shadows=false;
        if (line=="scaling=nearest") result.scaling=Scaling::nearest;
        else if (line=="scaling=linear") result.scaling=Scaling::linear;
        else if (line=="scaling=integer") result.scaling=Scaling::integer;
        else if (line=="scaling=pixel-art" && pixel_art) result.scaling=Scaling::pixel_art;
        else if (line=="fullscreen=1") result.fullscreen=true;
        else if (line=="fullscreen=0") result.fullscreen=false;
        else if (line=="clouds=1") result.clouds=true;
        else if (line=="clouds=0") result.clouds=false;
        else if (line=="trails=1") result.trails=true;
        else if (line=="trails=0") result.trails=false;
        else if (line=="explosions=1") result.explosions=true;
        else if (line=="explosions=0") result.explosions=false;
        else if (line=="afterburner=1") result.afterburner=true;
        else if (line=="afterburner=0") result.afterburner=false;
        else if (line=="widescreen=1") result.viewport=Viewport::wide16_9;
        else if (line=="widescreen=0") result.viewport=Viewport::original;
        else if (line=="ground=1") result.ground=true;
        else if (line=="ground=0") result.ground=false;
        else if (line=="interactive-landing=1") result.interactive_carrier=true;
        else if (line=="interactive-landing=0") result.interactive_carrier=false;
        else if (line=="interactive-rearm=1" || line=="interactive-rearm=0") legacy_rearm=line.back()=='1';
        else if (line=="interactive-tanker=1" || line=="interactive-tanker=0") {
            result.interactive_tanker=line.back()=='1';
            has_tanker=true;
        } else if (line=="interactive-runway=1" || line=="interactive-runway=0") {
            result.interactive_runway=line.back()=='1';
            has_runway=true;
        }
        else if (line=="stats=0") result.stats=Stats::off;
        else if (line=="stats=1") result.stats=Stats::fps;
        else if (line=="stats=2") result.stats=Stats::detailed;
    }
    // Explicit choices override the old combined switch in either file order.
    if(!has_tanker)result.interactive_tanker=legacy_rearm;
    if(!has_runway)result.interactive_runway=legacy_rearm;
    if(has_viewport)result.viewport=explicit_viewport;
    if(result.crt==Crt::arcade){if(!has_crt_scanlines)result.crt_scanlines=50;if(!has_crt_mask)result.crt_mask=35;}
    return result;
}
inline bool save_settings(const std::string& path, const Settings& settings) {
    if (settings.flight_effects>31 || settings.skies.layers>31 || settings.skies.light>Presentation::LivingSkies::night ||
        settings.skies.sea>Presentation::LivingSkies::sunset_ocean ||
        static_cast<unsigned>(settings.profile)>=std::size(profile_labels) ||
        std::find(std::begin(display_rates),std::end(display_rates),settings.display_hz)==std::end(display_rates) ||
        std::find(std::begin(window_heights),std::end(window_heights),settings.window_height)==std::end(window_heights) ||
        path.empty() || settings.enemy_sprite_pack>=enemy_sprite_pack_count || settings.lives>3 || settings.difficulty>3 || static_cast<unsigned>(settings.scaling)>3 ||
        static_cast<unsigned>(settings.stats)>2 || static_cast<unsigned>(settings.sprites)>=sprite_filter_count ||
        static_cast<unsigned>(settings.viewport)>=viewport_count || static_cast<unsigned>(settings.hud)>=hud_count ||
        static_cast<unsigned>(settings.crt)>=crt_count || settings.crt_scanlines>100 || settings.crt_mask>100 ||
        settings.sprite_pack.find_first_of("\r\n\0",0,3)!=std::string::npos ||
        settings.enemy_mask>=(1u<<enemy_sprite_pack_count) || (settings.enemy_mask&1) ||
        settings.hud_atlas.find_first_of("\r\n")!=std::string::npos ||
        settings.shader_preset.find_first_of("\r\n")!=std::string::npos || settings.shader_preset.find('\0')!=std::string::npos ||
        settings.shader_runtime.find_first_of("\r\n")!=std::string::npos || settings.shader_runtime.find('\0')!=std::string::npos) return false;
    const char* scales[]{"nearest","linear","integer","pixel-art"};
    const auto temporary=path+".tmp";
    std::ofstream file(temporary,std::ios::trunc);
    if (!file) return false;
    file << "AB2SETTINGS1\nscaling=" << scales[static_cast<int>(settings.scaling)]
         << "\nclouds=" << settings.clouds << "\ntrails=" << settings.trails
         << "\nexplosions=" << settings.explosions << "\nafterburner=" << settings.afterburner
         << "\nwidescreen=" << is_wide(settings) << "\nviewport=" << viewport_keys[static_cast<unsigned>(settings.viewport)] << "\nground=" << settings.ground << "\ninteractive-tanker=" << settings.interactive_tanker
         << "\ninteractive-runway=" << settings.interactive_runway
         << "\ninteractive-landing=" << settings.interactive_carrier
         << "\nhd-scenery-sprites=" << settings.hd_scenery_sprites
         << "\nhd-ground-service-sprites=" << settings.hd_ground_service_sprites
         << "\nhd-tanker-sprites=" << settings.hd_tanker_sprites
         << "\nhd-carrier-sprites=" << settings.hd_carrier_sprites
         << "\nhd-player-sprite=" << settings.hd_player_sprite
         << "\nhd-ground-sprites=" << settings.hd_ground_sprites
         << "\nhd-missile-sprites=" << settings.hd_missile_sprites
         << "\nhd-explosion-sprites=" << settings.hd_explosion_sprites
         << "\nhd-afterburner-sprites=" << settings.hd_afterburner_sprites
         << "\nhd-vulcan-sprites=" << settings.hd_vulcan_sprites
         << "\nhd-targeting-sprites=" << settings.hd_targeting_sprites
         << "\nhd-player-damage-sprites=" << settings.hd_player_damage_sprites
         << "\nhd-arcade-overlays=" << settings.hd_arcade_overlays
         << "\nhd-gameplay-hud=" << settings.hd_gameplay_hud
         << "\nflight-effects=" << settings.flight_effects
         << "\nsky-layers=" << settings.skies.layers << "\nsky-light=" << unsigned(settings.skies.light)
         << "\nsea-conditions=" << unsigned(settings.skies.sea)
         << "\ndetailed-horizon=" << settings.detailed_horizon
         << "\ndetailed-shadows=" << settings.detailed_shadows
         << "\nsprite-pack=" << settings.sprite_pack << "\nenemy-mask=" << settings.enemy_mask
         << "\nenemy-sprite-pack=" << enemy_sprite_packs[settings.enemy_sprite_pack].key
         << "\nhud=" << hud_keys[static_cast<unsigned>(settings.hud)] << "\nhud-atlas=" << settings.hud_atlas
         << "\ncrt=" << crt_keys[static_cast<unsigned>(settings.crt)] << "\ncrt-scanlines=" << settings.crt_scanlines << "\ncrt-mask=" << settings.crt_mask
         << "\nshader-preset=" << settings.shader_preset << "\nshader-runtime=" << settings.shader_runtime
         << "\nlives=" << settings.lives << "\ndifficulty=" << settings.difficulty
         << "\ngraphics-profile=" << int(settings.profile) << "\ndisplay-hz=" << settings.display_hz
         << "\nwindow-height=" << settings.window_height << "\nfullscreen=" << settings.fullscreen << "\nstats=" << static_cast<int>(settings.stats) << "\nsprites=" << sprite_filter_keys[static_cast<int>(settings.sprites)] << '\n';
    file.close();
    std::error_code ec;
    if (file) std::filesystem::rename(temporary, path, ec);
    if (!file || ec) {
        std::remove(temporary.c_str()); return false;
    }
    return true;
}
}
