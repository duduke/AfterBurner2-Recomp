#pragma once
#include "engine/game_session.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <tuple>

namespace Frontend::Missions {
struct Mission {
    const char *folder, *name, *objective, *hint;
};
inline constexpr Mission routes[]{
    {"night-raid","NIGHT RAID","12 TARGETS IN 100 SECONDS","EVADE THE SEARCHLIGHTS"},
    {"naval-assault","NAVAL ASSAULT","14 TARGETS IN 110 SECONDS","FIGHTERS AND SHIPS BOTH COUNT"},
    {"storm-front","STORM FRONT","SURVIVE THE STORM FOR 80 SECONDS","CORRECT FOR WIND AND TURBULENCE"},
    {"urban-trench","URBAN TRENCH","SURVIVE THE TRENCH FOR 75 SECONDS","FOLLOW THE LOW ROUTE BETWEEN TOWERS"},
    {"leviathan","LEVIATHAN","DESTROY THE BRIDGE WITHIN 120 SEC","BREAK ALL FOUR ENGINE PODS FIRST"},
    {"carrier-recovery","CARRIER RECOVERY","CATCH A WIRE AND LAUNCH AGAIN","126 TO 146 THEN FULL POWER TO GO"}
};
inline constexpr unsigned count=std::size(routes);
inline constexpr unsigned carrier=count-1;
inline constexpr const char* medals[]{"NO MEDAL","BRONZE  C","SILVER  B","GOLD  A"};

struct Record {
    unsigned rank{}, points{};
    bool beats(const Record& old) const {
        return std::tie(rank,points)>std::tie(old.rank,old.points);
    }
    std::string label() const {
        return rank ? std::string(medals[rank])+"  "+std::to_string(points) : "NONE";
    }
};

struct Records {
    std::filesystem::path path;
    std::array<Record,count> best{};
    void load(const std::string& settings) {
        best={};
        path.clear();
        if(settings.empty())return;
        path=std::filesystem::path(settings).parent_path()/"mission-bests.txt";
        std::ifstream input(path);
        std::string id;
        Record value;
        while(input>>id>>value.rank>>value.points)
            for(unsigned i=0;i<count;++i)
                if(id==routes[i].folder && value.rank<=3 && value.points<=999999990 && value.beats(best[i]))
                    best[i]=value;
    }
    bool save(unsigned index,Record value) {
        if(path.empty() || !value.rank || value.rank>3 || !value.beats(best[index]))return false;
        auto temporary=path;
        temporary+=".tmp";
        std::ofstream output(temporary);
        for(unsigned i=0;i<count;++i){
            const auto item=i==index?value:best[i];
            output<<routes[i].folder<<' '<<item.rank<<' '<<item.points<<'\n';
        }
        output.close();
        if(!output)return false;
        std::error_code ec;
        std::filesystem::rename(temporary,path,ec);
        if(ec)return false;
        best[index]=value;
        return true;
    }
};

// The native ranking score is packed BCD in tens.
inline unsigned points(uint32_t score) {
    unsigned result=0;
    for(int shift=28;shift>=0;shift-=4)result=result*10+((score>>shift)&15);
    return result*10;
}

struct Run {
    unsigned index{}, initial_lives{};
    bool active{}, campaign{}, finished{};
    Record result;
    std::string detail;
    Rearm::Grade trap=Rearm::Grade::none;

    void begin(unsigned mission,bool linked,unsigned lives) {
        *this={};
        active=true;
        index=mission;
        campaign=linked;
        initial_lives=lives;
    }
    bool next() const {return campaign && result.rank && index+1<count;}
    bool observe(const GameSession& game) {
        if(!active || finished)return false;
        const auto status=game.run_status();
        const auto losses=initial_lives-std::min<unsigned>(initial_lives,status.lives);
        auto finish=[&](unsigned rank,const std::string& reason){
            finished=true;
            result={rank,points(status.score)};
            detail=reason;
            return true;
        };
        if(status.mode!=16)return finish(0,status.lives?"FLIGHT ENDED":"OUT OF AIRCRAFT");
        const unsigned rating=3-std::min(2u,losses);
        if(index==carrier){
            const auto& hud=game.rearm_hud();
            using Grade=Rearm::Grade;
            if(hud.carrier && hud.grade!=Grade::none){
                if(hud.grade==Grade::bolter || hud.grade==Grade::crash)return finish(0,hud.prompt);
                trap=hud.grade;
            }
            if(trap!=Grade::none && (hud.phase==Rearm::Phase::complete || !game.custom_stage_in_slot())){
                const unsigned grade=trap==Grade::perfect?3:trap==Grade::good?2:1;
                return finish(grade,grade==3?"PERFECT TRAP AND LAUNCH":grade==2?"GOOD TRAP AND LAUNCH":"ROUGH TRAP AND LAUNCH");
            }
        }
        using Phase=CustomStage::BossFight::Phase;
        if(game.boss_phase()==Phase::destroyed)return finish(rating,"BRIDGE DESTROYED");
        if(game.boss_phase()==Phase::escaped)return finish(0,"LEVIATHAN ESCAPED");
        if(const auto* view=game.conditions_view();view && *view->result){
            const auto progress=view->target?std::to_string(view->kills)+" OF "+std::to_string(view->target)+" TARGETS":
                                              std::to_string(unsigned(view->time_limit))+" SECONDS SURVIVED";
            return finish(std::string_view(view->result)=="MISSION COMPLETE"?rating:0,progress);
        }
        if(!game.custom_stage_in_slot())return finish(0,"OBJECTIVE INCOMPLETE");
        return false;
    }
};
}
