#include "frontend/arcade_plus.hpp"
#include "frontend/native_practice.hpp"
#include <iostream>

using namespace Frontend::Plus;

static void require(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}

int main()try{
    require(roms.load_aburner2(),"ROMs required");
    const Switches dips{255,255,221};
    fs::path folder="build/arcade-plus-test";
    fs::create_directories(folder);
    auto settings=(folder/"test.cfg").string();
    GameSession game(roms);
    Frontend::NativePractice practice;
    Run attack;
    attack.begin(Mode::attack,3,0,dips,settings);
    fs::remove(attack.record); // Clear only the test fixture before loading a fresh run.
    auto race=[&]{
        practice.start(game,1,dips);
        const auto start=game.run_status();
        attack.begin(Mode::attack,start.lives,start.score,dips,settings);
        Run endurance;
        endurance.begin(Mode::survival,start.lives,start.score,dips,settings);
        std::cout<<"Start mode "<<start.mode<<" lives "<<start.lives<<" stage "<<game.stage_position()<<std::endl;
        while(attack.active() && attack.frames<5000){
            auto f=attack.frames;
            GameControls controls{};
            controls.throttle=1;controls.cannon=true;controls.missile=f%45<8;
            controls.stick_x=.8f*std::sin(f*.018);
            controls.stick_y=.45f*std::sin(f*.012);
            require(game.advance(controls),"Practice paused");
            game.take_audio();
            attack.observe(game.run_status(),game.stage_position(),0);
            endurance.observe(game.run_status(),game.stage_position(),0);
        }
        require(endurance.wave>1 || endurance.outcome=="AIRCRAFT LOST","Actual survival wave stalled");
        std::cout<<"Survival wave "<<endurance.wave<<" after "<<endurance.frames<<" frames "<<endurance.outcome<<std::endl;
        std::cout<<"Time Attack "<<attack.outcome<<" "<<attack.frames<<" frames, score "<<attack.score<<std::endl;
        require(attack.outcome=="STAGE CLEARED","Stage 1 route failed");
    };
    race();
    auto first=attack;
    require(attack.save()=="NEW PERSONAL BEST","Save failed");
    race();
    require(attack.frames==first.frames && attack.score==first.score && attack.best==first.frames &&
        attack.save().empty(),"Result or saved best diverged");
    attack.begin(Mode::attack,3,0,{255,255,0},settings);
    require(!attack.best,"DIP mismatch reused record");
    Run survival;
    survival.begin(Mode::survival,3,0,dips,settings);
    require(survival.record!=first.record,"Modes share best");
    for(unsigned i=0;i<Run::wave_frames;++i)survival.observe({16,3,0x1000},1,0);
    require(survival.active() && survival.wave==2 && survival.target()==20000,"Wave did not escalate");
    for(unsigned i=0;i<Run::wave_frames;++i)survival.observe({16,3,0x2000},1,0);
    require(survival.outcome=="TARGET MISSED","Wave did not require new points");
    survival.begin(Mode::survival,3,0,dips,settings);
    require(survival.observe({16,2,0},1,0) && survival.outcome=="AIRCRAFT LOST","Extra life allowed");

    Replay replay;
    replay.path=folder/"flight.phys";
    practice.arcade(game,dips);
    {
        PhysicalRecording record(replay.path.string(),roms,dips);
        for(unsigned i=0;i<1250;++i){
            GameControls input{std::sin(i*.1f),std::cos(i*.2f),float(i%256)/128-1,
                i%4==0,i%11==1,i>=360 && i<372,i>=420 && i<432};
            record.append(i,input);
            game.advance(input);game.take_audio();
        }
    }
    const auto status=game.run_status();
    auto expected=game.info();
    replay.read(PhysicalRecording::identity(roms),true);
    require(replay.error.empty() && replay.inputs.size()==expected.number,"Recording rejected");
    practice.arcade(game,replay.dips);
    Run run;
    run.begin(Mode::replay,0,0,dips,settings);
    for(auto input:replay.inputs){
        require(run.active(),"Replay stopped early");
        game.advance(input);game.take_audio();
        run.observe(game.run_status(),game.stage_position(),replay.count);
    }
    require(!run.active() && game.info().number==expected.number && game.info().time_ns==expected.time_ns &&
        game.run_status().score==status.score && game.run_status().mode==status.mode &&
        game.run_status().lives==status.lives,"Playback diverged");
    auto wrong=PhysicalRecording::identity(roms);
    ++wrong.back().second;
    replay.read(wrong,true);
    require(replay.error=="ROM OR SETTINGS MISMATCH" && replay.inputs.empty(),"Wrong PCM ROM admitted");
    std::ofstream(replay.path,std::ios::app)<<"99\n";
    replay.read(PhysicalRecording::identity(roms),true);
    require(replay.inputs.empty() && !replay.error.empty(),"Trailing data accepted");
    std::ofstream(replay.path.string()+".json")<<"{}";
    replay.read(PhysicalRecording::identity(roms),false);
    require(replay.error=="ROM OR SETTINGS MISMATCH","Invalid metadata accepted");
    std::cout<<"Arcade Plus repeat, records, survival gates and 1250-frame playback passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
