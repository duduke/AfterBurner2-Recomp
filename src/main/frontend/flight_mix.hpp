#pragma once
#include "hwaudio/object_audio_tracking.hpp"

namespace Frontend {
// One envelope on the 48 kHz presentation timeline. A short hold bridges
// intermittent tracking, then the mix recovers gradually after the pass.
class ThreatMix {
    unsigned hold{};
    float level{};
public:
    static bool warning(const ObjectAudio::Flight& f){
        return f.active&&(f.enemy_launch||(f.missile.distance>0&&f.missile.distance<8500&&
            (f.missile.closing_speed>0||f.missile.distance<2200)));
    }
    float tick(bool alert){
        if(alert)hold=4800;
        else if(hold)--hold;
        level=hold?std::min(1.f,level+1.f/720):std::max(0.f,level-1.f/16800);
        return level;
    }
};

// Two damped stereo reflections per chip. Only fixed cockpit effects feed
// the delay line. Music, direct cues and directional warnings stay dry.
class FlightReflections {
    using Stereo=std::array<float,2>;
    std::vector<Stereo> history;
    unsigned cursor{},early{},late{};
    Stereo filtered{};
    ObjectAudio::Space current{};
    float first{},second{},damping{},fade{};
public:
    void select(ObjectAudio::Space space,unsigned rate){
        using Space=ObjectAudio::Space;
        if(current==space)return;
        current=space;
        if(space==Space::dry)return;
        history.assign(8192,Stereo{});
        cursor=0;filtered={};fade=0;
        auto taps=[&](unsigned a,unsigned b,float left,float right,float hz){
            early=rate*a/1000;late=rate*b/1000;
            first=left;second=right;
            damping=1-std::exp(-2*ObjectAudio::pi*hz/rate);
        };
        switch(space){
        case Space::canyon:taps(67,119,.24f,.14f,2600);break;
        case Space::deck:taps(9,23,.19f,.10f,5500);break;
        case Space::ocean:taps(32,58,.065f,.028f,1500);break;
        case Space::dry:break;
        }
    }
    Stereo process(float left,float right){
        if(current==ObjectAudio::Space::dry)return {};
        constexpr unsigned mask=8191;
        const auto& a=history[(cursor-early)&mask];
        const auto& b=history[(cursor-late)&mask];
        fade=std::min(1.f,fade+.001f);
        Stereo wet{fade*(first*a[1]+second*b[0]),fade*(first*a[0]+second*b[1])};
        filtered[0]+=damping*(left-filtered[0]);
        filtered[1]+=damping*(right-filtered[1]);
        for(float& v:filtered)if(std::abs(v)<1e-12f)v=0;
        history[cursor]=filtered;
        cursor=(cursor+1)&mask;
        return wet;
    }
};
}
