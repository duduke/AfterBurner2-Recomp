#pragma once
#include "frontend/bundled_aircraft.hpp"
#include "frontend/native_settings.hpp"
#include <map>
#include <sstream>
#include <iomanip>

namespace Frontend {

// Each category has one preference, even when it spans several manifests.
struct SpriteCategory {
    const char* key;
    const char* label;
    bool Settings::*enabled;
};
inline constexpr SpriteCategory sprite_categories[]{
    {"player","PLAYER AIRCRAFT",&Settings::hd_player_sprite},
    {"ground","GROUND TARGETS",&Settings::hd_ground_sprites},
    {"missiles","MISSILES",&Settings::hd_missile_sprites},
    {"explosions","EXPLOSIONS",&Settings::hd_explosion_sprites},
    {"tanker","REFUELING TANKER",&Settings::hd_tanker_sprites},
    {"carrier","AIRCRAFT CARRIER",&Settings::hd_carrier_sprites},
    {"service","GROUND SERVICE",&Settings::hd_ground_service_sprites},
    {"scenery","SCENERY",&Settings::hd_scenery_sprites},
    {"flames","AFTERBURNER FLAMES",&Settings::hd_afterburner_sprites},
    {"vulcan","VULCAN TRACERS",&Settings::hd_vulcan_sprites},
    {"targeting","TARGETING SPRITES",&Settings::hd_targeting_sprites},
    {"damage","F-14 DAMAGE & CRASH",&Settings::hd_player_damage_sprites},
    {"horizon","ROLLING HORIZON",&Settings::detailed_horizon},
    {"shadows","CAST SHADOWS",&Settings::detailed_shadows},
    {"overlays","ARCADE OVERLAYS",&Settings::hd_arcade_overlays},
    {"hud","GAMEPLAY HUD",&Settings::hd_gameplay_hud},
};
struct SpritePack {
    using Path=std::filesystem::path;
    std::map<std::string,std::vector<Path>> files;
#ifdef SDL_PLATFORM_ANDROID
    mutable std::map<Path,Path> materialized;
#endif
    bool has(const std::string& key)const{return files.contains(key);}
    Path first(const std::string& key)const{return has(key)?files.at(key).front():Path{};}
    void select(Settings& value,const std::string& source)const{
        value.sprite_pack=source;
        value.enemy_sprite_pack=0;
        value.enemy_mask=0;
        for(unsigned i=1;i<enemy_sprite_pack_count;++i)
            if(has(enemy_sprite_packs[i].key))value.enemy_mask|=1u<<i;
        for(const auto& group:sprite_categories)value.*group.enabled=has(group.key);
    }
    void append(std::vector<Path>& out,const std::string& key,const Path& settings)const{
        if(!has(key))return;
        for(const auto& file:files.at(key)){
#ifdef SDL_PLATFORM_ANDROID
            // APK contents are immutable for this selection. Materialize each
            // manifest and its PNGs once, including across Advanced edits.
            if(auto it=materialized.find(file);it!=materialized.end()){
                out.push_back(it->second);continue;
            }
#endif
            out.push_back(bundled_aircraft(file,settings));
#ifdef SDL_PLATFORM_ANDROID
            materialized.emplace(file,out.back());
#endif
        }
    }
    void scene_paths(const Settings& value,const Path& settings,const Path& override_file,
            std::vector<Path>& scene,std::vector<Path>& damage)const{
        if(!override_file.empty())scene.push_back(override_file);
        else for(unsigned i=1;i<enemy_sprite_pack_count;++i){
            if(value.sprite_pack.empty()?value.enemy_sprite_pack==i:bool(value.enemy_mask&(1u<<i)))
                append(scene,enemy_sprite_packs[i].key,settings);
        }
        for(const auto& group:sprite_categories){
            const auto enabled=group.enabled;
            if(!(value.*enabled) || enabled==&Settings::hd_player_sprite ||
                enabled==&Settings::detailed_horizon || enabled==&Settings::detailed_shadows)continue;
            // Radar and the standalone targeting pack share marker frames.
            if(enabled==&Settings::hd_targeting_sprites && value.hd_gameplay_hud && has("target-lock"))
                append(scene,"target-lock",settings);
            else append(enabled==&Settings::hd_player_damage_sprites?damage:scene,group.key,settings);
        }
    }
    static SpritePack read(const std::string& source){
        namespace fs=std::filesystem;
        const bool bundled=source.empty() || source=="hd";
        Path path=bundled?"assets/hd.spritepack":Path(source);
        std::error_code ec;
        if(bundled && !fs::is_regular_file(path,ec))
            if(const auto* base=SDL_GetBasePath();base && fs::is_regular_file(Path(base)/path,ec))path=Path(base)/path;
        std::unique_ptr<SDL_IOStream,decltype(&SDL_CloseIO)> input(SDL_IOFromFile(path.generic_string().c_str(),"rb"),SDL_CloseIO);
        const auto size=input?SDL_GetIOSize(input.get()):0;
        if(size<=0 || size>65536)throw std::runtime_error("Missing or oversized sprite mapping");
        std::string data(size,'\0');
        if(SDL_ReadIO(input.get(),data.data(),data.size())!=data.size() || data.find('\0')!=std::string::npos)
            throw std::runtime_error("Cannot read sprite mapping");
        std::istringstream lines(data);
        std::string line;
        SpritePack result;
        bool header=false;
        unsigned count=0;
        while(std::getline(lines,line)){
            std::istringstream row(line);
            std::string key,file,extra;
            if(!(row>>key) || key.starts_with('#'))continue;
            if(!header){
                if(key!="sprite-pack" || !(row>>file) || file!="1" || row>>extra)
                    throw std::runtime_error("Expected sprite-pack 1");
                header=true;continue;
            }
            if(!(row>>std::quoted(file)) || file.empty() || row>>extra || ++count>128)
                throw std::runtime_error("Invalid sprite mapping for "+key);
            const bool atlas=key=="hud-atlas" || key=="text-atlas" || key=="scoreboard-atlas";
            const bool directory=key=="horizon" || key=="shadows";
            bool known=atlas || key=="target-lock";
            for(const auto& group:sprite_categories)known|=key==group.key;
            for(int i=1;i<enemy_sprite_pack_count;++i)known|=key==enemy_sprite_packs[i].key;
            if(!known)throw std::runtime_error("Unknown sprite category "+key);
            const Path relative(file);
            if(!directory && relative.extension()!=(atlas?".png":".aircraft"))
                throw std::runtime_error("Wrong file type for "+key);
            Path resolved;
#ifdef SDL_PLATFORM_ANDROID
            if(bundled){
                if(relative.has_root_path() || relative.lexically_normal()!=relative || relative.begin()->string()=="..")
                    throw std::runtime_error("Invalid APK sprite path");
                resolved=path.parent_path()/relative;
            }else
#endif
            {
                resolved=AircraftPack::image_file(path,relative);
                if(!(directory?fs::is_directory(resolved):fs::is_regular_file(resolved)))
                    throw std::runtime_error("Missing sprite asset "+file);
            }
            auto& items=result.files[key];
            if((!items.empty() && (atlas || directory || key=="player")) ||
                std::find(items.begin(),items.end(),resolved)!=items.end())
                throw std::runtime_error("Duplicate sprite mapping for "+key);
            items.push_back(resolved);
        }
        if(!count)throw std::runtime_error("Empty sprite mapping");
        if(result.has("hud")!=result.has("hud-atlas") || result.has("overlays")!=result.has("text-atlas") ||
            result.has("overlays")!=result.has("scoreboard-atlas") ||
            (result.has("target-lock") && !result.has("targeting")))
            throw std::runtime_error("Incomplete sprite atlas or targeting group");
        return result;
    }
};
}
