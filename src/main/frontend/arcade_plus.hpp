#pragma once
#include "engine/game_session.hpp"
#include "engine/physical_recording.hpp"
#include "frontend/missions.hpp"
#include <filesystem>
#include <sstream>
#include <vector>

namespace Frontend::Plus {
namespace fs=std::filesystem;
using Switches=std::array<uint8_t,3>;
enum class Mode { off, attack, survival, replay };

inline std::string elapsed(uint64_t frames){
    const auto cs=uint64_t(std::llround(frames*GameSession::frame_seconds*100));
    std::ostringstream out;
    out<<cs/6000<<':'<<std::setfill('0')<<std::setw(2)<<cs/100%60<<'.'<<std::setw(2)<<cs%100;
    return out.str();
}

struct Replay {
    fs::path path;
    Switches dips{};
    unsigned count{};
    std::string error,rom_id;
    std::vector<GameControls> inputs;

    // AB2PHYS1 stores quantized ADC readings. Refuse any sample the
    // frontend cannot reproduce exactly, including unused channels.
    static GameControls decode(const ArcadeInputs& pins){
        const auto& a=pins.analog;
        const auto b=pins.buttons;
        GameControls controls{(a[0]-128)/96.f,(a[1]-128)/64.f,(a[2]-128)/(a[2]<128?128.f:127.f),
            !(b&16),!(b&32),!(b&64),!(b&8)};
        const auto check=arcade_inputs(controls);
        if(check.buttons!=b || check.analog!=a)throw std::runtime_error("UNSUPPORTED INPUT PINS");
        return controls;
    }

    void read(const PhysicalRecording::Identity& rom,bool playback){
        inputs.clear();error.clear();count=0;
        try{
            std::error_code ec;
            if(fs::file_size(path,ec)>64000000 || ec)throw std::runtime_error("INVALID REPLAY FILE");
            std::ifstream file(path);
            std::string magic;
            if(!std::getline(file,magic) || (magic!="AB2PHYS1" && magic!="AB2PHYS1\r"))
                throw std::runtime_error("EXPECTED AB2PHYS1");
            if(!(file>>count) || !count || count>1000000)throw std::runtime_error("INVALID REPLAY LENGTH");
            const auto byte=[&](){
                unsigned value{};
                if(!(file>>value) || value>255)throw std::runtime_error("BAD REPLAY DATA");
                return uint8_t(value);
            };
            for(auto& d:dips)d=byte();
            auto sidecar=path;sidecar+=".json";
            if(!fs::is_regular_file(sidecar,ec))throw std::runtime_error("MISSING JSON SIDECAR");
            if(fs::file_size(sidecar,ec)>4096 || ec)throw std::runtime_error("BAD REPLAY METADATA");
            std::ifstream meta(sidecar);
            if(!meta)throw std::runtime_error("MISSING JSON SIDECAR");
            std::ostringstream expected;
            PhysicalRecording::describe(expected,rom,dips);
            // Accept both LF and CRLF output from the native recorder.
            std::string line;
            std::istringstream canonical(expected.str());
            while(std::getline(canonical,line)){
                std::string actual;
                if(!std::getline(meta,actual) || (actual!=line && actual!=line+"\r"))
                    throw std::runtime_error("ROM OR SETTINGS MISMATCH");
            }
            if(!(meta>>std::ws).eof())throw std::runtime_error("BAD REPLAY METADATA");
            std::ostringstream id;
            id<<std::uppercase<<std::hex<<rom[0].second;
            rom_id=id.str().substr(0,8);
            if(!playback)return;
            inputs.reserve(count);
            for(unsigned i=0;i<count;++i){
                unsigned frame{};
                if(!(file>>frame) || frame!=i)throw std::runtime_error("MISSING REPLAY FRAME");
                ArcadeInputs pins;
                pins.buttons=byte();
                for(auto& a:pins.analog)a=byte();
                inputs.push_back(decode(pins));
            }
            if(!(file>>std::ws).eof())throw std::runtime_error("EXTRA REPLAY DATA");
        }catch(const std::runtime_error& e){error=e.what();inputs.clear();}
    }
};

struct Run {
    Mode mode{};
    uint64_t frames{},best{};
    unsigned previous_lives{},score{},wave_score{},wave{1};
    std::string outcome;
    fs::path record;
    static constexpr unsigned wave_frames=unsigned(20/GameSession::frame_seconds+.5);
    unsigned target()const{return 10000*wave;}
    bool active()const{return mode!=Mode::off && outcome.empty();}
    void begin(Mode choice,unsigned lives,uint32_t packed,Switches dips,const std::string& settings){
        *this={};
        mode=choice;previous_lives=lives;score=wave_score=Missions::points(packed);
        if(choice==Mode::replay || settings.empty())return;
        auto key=settings+(choice==Mode::attack?".attack-1-2-v1":".survival-1-v1");
        for(auto d:dips)key+="-"+std::to_string(d);
        record=key;
        uint64_t saved{};
        if(std::ifstream(record)>>saved && saved<=UINT32_MAX)best=saved;
    }
    std::string save(){
        if(!frames || record.empty() || mode==Mode::replay ||
            (mode==Mode::attack && (outcome!="STAGE CLEARED" || (best && best<=frames))) ||
            (mode==Mode::survival && best>=frames))return {};
        auto tmp=record;tmp+=".tmp";
        std::ofstream out(tmp);
        out<<frames<<'\n';out.close();
        if(!out)return "BEST SAVE FAILED";
        std::error_code ec;
        fs::rename(tmp,record,ec);
        if(ec)return "BEST SAVE FAILED";
        best=frames;
        return "NEW PERSONAL BEST";
    }
    bool observe(GameSession::RunStatus status,unsigned stage,unsigned replay_length){
        if(!active())return false;
        ++frames;
        score=Missions::points(status.score);
        if(mode==Mode::replay){
            if(frames==replay_length)outcome="REPLAY COMPLETE";
        }else if(mode==Mode::attack){
            if(stage==2)outcome="STAGE CLEARED";
            else if(status.mode!=16 || !status.lives)outcome="RUN ENDED";
        }else if(status.mode!=16 || status.lives<previous_lives)outcome="AIRCRAFT LOST";
        else if(frames%wave_frames==0){
            if(score<wave_score || score-wave_score<target())outcome="TARGET MISSED";
            else {wave_score=score;++wave;}
        }
        previous_lives=status.lives;
        return !outcome.empty();
    }
    std::string label()const{
        if(mode==Mode::survival)return "W"+std::to_string(wave)+" "+std::to_string(score-std::min(score,wave_score))+
            "/"+std::to_string(target())+" "+elapsed(wave_frames-frames%wave_frames);
        return (mode==Mode::attack?"TIME ATTACK ":"REPLAY ")+elapsed(frames);
    }
};
}
