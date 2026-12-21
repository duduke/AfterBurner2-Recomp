#pragma once
#include "hwaudio/object_audio_tracking.hpp"

namespace Frontend {
// Original procedural layers, clocked by the existing 31,250 Hz presentation
// stream. No extra device voices, emulated commands or game RNG calls.
class FlightSound {
    struct Noise {
        uint32_t seed;
        float low{},high{};
        float band(float fast,float slow){
            seed=1664525u*seed+1013904223u;
            const float white=float(seed>>8)/8388608.f-1;
            high+=fast*(white-high);
            low+=slow*(white-low);
            return high-low;
        }
    };
    Noise exhaust{12345};
    float phase{},power{},level{};
public:
    struct Sample {
        float engine{},background{1};
        std::array<float,ObjectAudio::directions> pass{};
    };
    // Native coordinates have no physical distance calibration. Use a
    // bounded presentation ratio, never a device or chip sample-rate change.
    static float pitch_ratio(float closing_speed){
        return 1.f/(1.f-std::clamp(closing_speed/65000.f,-.25f,.20f));
    }
private:
    struct Pass {
        Noise noise;
        float phase{},ratio{1},brightness{};
        std::array<float,ObjectAudio::directions> gains{};

        void mix(const ObjectAudio::Contact& contact,bool enabled,bool doppler,
                 bool missile,std::span<Sample> frames){
            const float radius=missile?8500.f:6500.f;
            const float proximity=enabled&&contact.distance>0?
                std::max(0.f,1-contact.distance/radius):0;
            if(!proximity&&brightness<1e-8f){
                brightness=0;ratio=1;gains={};
                return;
            }
            const auto [x,y,z]=contact.bearing;
            auto targets=ObjectAudio::weights(x,y,z);
            for(auto& v:targets)v*=(missile?.27f:.42f)*proximity*proximity;
            for(auto& gain:gains)if(gain<1e-9f)gain=0;
            const float pitch=doppler&&proximity?pitch_ratio(contact.closing_speed):1.f;
            for(auto& frame:frames){
                ratio+=.002f*(pitch-ratio);
                brightness+=.001f*(proximity-brightness);
                phase+=(missile?1080.f:220.f)*ratio/31250.f;
                if(phase>=1)phase-=1;
                const float whine=std::sin(2*ObjectAudio::pi*phase);
                const float rush=missile?
                    noise.band(.62f*ratio,.16f*ratio)+.14f*whine:
                    noise.band((.16f+.33f*brightness)*ratio,.035f*ratio)+.07f*whine;
                for(unsigned d=0;d<gains.size();++d){
                    gains[d]+=.002f*(targets[d]-gains[d]);
                    frame.pass[d]+=rush*gains[d]*(missile?1.f:frame.background);
                }
            }
        }
    };
    Pass jet{{34567}},weapon{{56789}};

    // Separate from deck reflections. The forward rush crosses under the
    // listener on contact. Keep the impact on the first observed transition
    // only, including when enabling this layer in the middle of a rollout.
    struct Carrier {
        Noise air{74443},wheel{42871};
        bool approaching{};
        float rush{},roll{},impact{},spin{},ring{};
        void mix(ObjectAudio::Landing landing,std::span<Sample> frames){
            if(frames.empty())return;
            if(approaching&&landing.active&&landing.contact){impact=1;ring=0;}
            approaching=landing.active&&!landing.contact;
            if(!landing.active){
                impact=0;
                if(rush+roll<1e-7f){rush=roll=0;return;}
            }
            const float approach=approaching?.02f+.16f*landing.proximity*landing.proximity:0;
            const float speed=landing.active&&landing.contact?landing.roll_speed:0;
            for(auto& frame:frames){
                rush+=.0015f*(approach-rush);
                roll+=.002f*(speed-roll);
                const float wind=air.band(.20f,.012f)*rush;
                spin+=(18+46*roll)/31250.f;
                if(spin>=1)spin-=1;
                const float tread=wheel.band(.059f,.006f);
                const float rumble=roll*(.17f*tread+.014f*std::sin(2*ObjectAudio::pi*spin));
                float strike=0;
                if(impact>1e-5f){
                    ring+=(72+56*impact)/31250.f;
                    const float angle=2*ObjectAudio::pi*ring;
                    strike=impact*(.103f*std::sin(angle)+.032f*std::sin(4.7f*angle)+.21f*tread);
                    impact*=.99958f;
                }
                // The lowest elevation ring has front at 0 and rear at 4.
                frame.pass[0]+=wind+.32f*strike;
                frame.pass[4]+=rumble+.68f*strike;
            }
        }
    } carrier;

public:
    void render(const ObjectAudio::Flight& flight,bool engine,bool flybys,std::span<Sample> frames,
                bool missiles=false,bool doppler=false,bool landing=false){
        const float speed=std::min(1.f,flight.speed/766.f);
        const float thrust=std::min(1.f,.8f*speed+(flight.boost?.35f:0.f));
        const bool running=flight.active||flight.departure||flight.space==ObjectAudio::Space::deck;
        const float target=engine&&running?.04f+.095f*thrust:0;
        if(level<1e-9f)level=0;
        if(power<1e-9f)power=0;
        for(auto& frame:frames){
            // Slow turbine spool, faster amplitude and bearing response.
            power+=.00025f*(thrust-power);
            level+=.001f*(target-level);
            phase+=(85+135*power)/31250.f;
            if(phase>=1)phase-=1;
            const float turbine=std::sin(2*ObjectAudio::pi*phase);
            frame.engine=frame.background*level*(exhaust.band(.09f+.12f*power,.009f)+.05f*turbine);
            frame.pass={};
        }
        if(landing)carrier.mix(flight.landing,frames);else carrier={};
        jet.mix(flight.aircraft,flight.active&&flybys,doppler,false,frames);
        weapon.mix(flight.missile,flight.active&&missiles,doppler,true,frames);
    }
};
}
