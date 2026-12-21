#include "frontend/missions.hpp"
#include "frontend/native_practice.hpp"
#include "frontend/native_custom_stage.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace M = Frontend::Missions;

// Ordinary joystick and button inputs after the same cold start as the menu.
// No board writes, extra credits, invulnerability or skipped gameplay frames.
GameControls flight(unsigned index,int frame,const GameSession& game,bool miss) {
    GameControls input;
    if(index==M::carrier) {
        if(miss)return input;
        const auto& hud=game.rearm_hud();
        input.stick_x=std::clamp(-hud.localizer*1.5f,-1.f,1.f);
        input.stick_y=hud.phase==Rearm::Phase::flare?.2f:std::clamp(hud.glideslope*2,-1.f,1.f);
        input.throttle=hud.grade==Rearm::Grade::none?.1f:1.f;
        return input;
    }
    input.cannon=true;
    input.missile=frame%12<5;
    if(index==2 || index==3){
        const float rate=index==2?.06f:.038f;
        input.stick_x=std::sin(frame*rate)>0?1.f:-1.f;
        input.stick_y=std::cos(frame*.056);
    }else{
        input.stick_x=.85f*std::sin(frame*.048);
        input.stick_y=.6f*std::cos(frame*.033);
        if(auto boss=game.boss_view();boss && !boss->parts.empty() && !boss->parts.back().shielded){
            input.stick_x=.6f*std::sin(frame*.061);
            input.stick_y=-.9f;
        }
    }
    return input;
}

void verify_poses(const CustomStage::StagePackage& pack) {
    using Frontend::StagePose;
    const auto check=[](StagePose pose, const CustomStage::DecodedImage* expected,bool mirrored){
        if(!expected || pose.image!=expected || pose.mirror!=mirrored)
            throw std::runtime_error("incorrect custom stage pose or orientation");
    };
    const auto& def=pack.definition;
    if(def.boss){
        for(int bank=-2;bank<=2;++bank){
            const auto& hull=def.boss->hull_asset;
            check(StagePose::hull(pack,bank*.13),pack.image(bank ?
                pack.pose_path(hull,std::to_string(std::abs(bank))) : hull).get(),bank<0);
        }
    }else if(def.carrier_art){
        const auto& jet=def.carrier_art->jet;
        for(int side=-1;side<=1;++side)
            check(StagePose::parked(pack,side*.25,false),pack.image(side ? pack.pose_path(jet,"1") : jet).get(),side>0);
    }else{
        const auto& f=def.conditions.fighter_art;
        const auto& s=def.conditions.ship_art;
        for(int row=0;row<3;++row)for(int bank=-1;bank<=1;++bank){
            auto file=!bank && row==1 ? f : pack.pose_path(f,std::to_string(row)+(bank ? "-bank" : ""));
            check(StagePose::fighter(pack,130-row*40,bank*.3),pack.image(file).get(),bank<0);
        }
        for(int side=-1;side<=1;++side)
            check(StagePose::ship(pack,160+side*60),pack.image(side ? pack.pose_path(s,side<0 ? "1" : "2") : s).get(),false);
        auto legacy=pack;
        legacy.images.erase(pack.pose_path(f,"1-bank"));
        check(StagePose::fighter(legacy,90,-.3),pack.image(f).get(),false);
    }
    // A single logical pixel must retain three distinct subpixels in HD.
    CustomStage::DecodedImage rgb{3,1,{255,0,0,255,0,255,0,255,0,0,255,255}};
    std::array<uint32_t,9> pixels{};
    Frontend::StageCanvas canvas{pixels,3,3,3};
    canvas.sprite({&rgb,true},.5,.5,1,1,0);
    if(pixels[0]!=0xff0000ff || pixels[1]!=0xff00ff00 || pixels[2]!=0xffff0000)
        throw std::runtime_error("custom HD layer lost subpixel detail or reflection");
}

void sequence_settings_test(){
    Roms rom;
    if(!rom.load_aburner2())throw std::runtime_error("ROM load failed");
    for(unsigned stage:{3u,5u}){
        GameSession game(rom);
        Frontend::NativePractice practice;
        const bool tanker=stage==3;
        const auto expected=tanker?Rearm::Kind::refuel:Rearm::Kind::landing;
        game.set_interactive_tanker(tanker);
        game.set_interactive_runway(!tanker);
        practice.start(game,stage,{255,255,221});
        for(int f=0;f<1600 && game.rearm_hud().kind==Rearm::Kind::none;++f)game.advance({});
        if(game.rearm_hud().kind!=expected || game.rearm_hud().carrier)
            throw std::runtime_error("missing interactive sequence in stage "+std::to_string(stage));
        game.set_interactive_carrier(true);
        game.set_interactive_tanker(true);
        game.set_interactive_runway(true);
        if(game.rearm_hud().kind!=expected)throw std::runtime_error("unrelated switch reset current sequence");
        game.set_interactive_tanker(!tanker);
        game.set_interactive_runway(tanker);
        for(int i=0;i<10;++i){
            game.advance({});
            if(game.rearm_hud().kind!=Rearm::Kind::none)
                throw std::runtime_error("disabled sequence remained active");
        }
    }
    std::cout<<"Independent Stage 3 tanker and Stage 5 runway controls passed\n";
}

void finale_test(bool miss){
    Roms rom;
    if(!rom.load_aburner2())throw std::runtime_error("ROM load failed");
    GameSession game(rom),reference(rom);
    Frontend::NativePractice practice;
    game.set_interactive_tanker(false);
    game.set_interactive_runway(false);
    game.set_interactive_carrier(true);
    for(auto* g:{&game,&reference})practice.start(*g,23,{255,255,221});
    unsigned final_frames=0,rollout=0;
    for(int frame=0;frame<1100;++frame){
        auto input=flight(M::carrier,frame,game,false);
        if(miss){input.stick_x=1;input.throttle=1;}
        game.advance(input);reference.advance(input);
        if(game.info().time_ns!=reference.info().time_ns||game.info().number!=reference.info().number||
           game.take_audio()!=reference.take_audio()||game.run_status().score!=reference.run_status().score||
           game.run_status().lives!=reference.run_status().lives||reference.rearm_hud().finale)
            throw std::runtime_error("finale changed arcade timeline, score, lives or sound");
        const auto& h=game.rearm_hud();
        if(!h.finale)continue;
        if(h.phase==Rearm::Phase::final_approach)++final_frames;
        if(h.phase==Rearm::Phase::rollout){
            ++rollout;
            if(miss?h.grade!=Rearm::Grade::bolter:(h.grade!=Rearm::Grade::perfect||h.wire!=3))
                throw std::runtime_error(std::string("unexpected carrier grade ")+h.prompt+" "+h.detail);
        }
    }
    if(final_frames<600||rollout!=140)throw std::runtime_error("incomplete carrier sequence");
    std::cout<<"Stage 23 "<<(miss?"missed approach":"third wire")<<" passed, "<<final_frames
             <<" approach frames and "<<rollout<<" rollout frames, original time and audio preserved\n";
}

int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("expected a mission folder name");
    const std::string name=argv[1];
    if(name=="sequence-settings"){sequence_settings_test();return 0;}
    if(name=="final-carrier"||name=="final-bolter"){finale_test(name=="final-bolter");return 0;}
    const bool miss=name=="miss-deck";
    unsigned index=0;
    while(index<M::count && M::routes[index].folder!=(miss?"carrier-recovery":name))++index;
    const bool standalone=index==M::count;
    const bool sweep=name=="canyon-combat" || name=="iron-trench";
    const bool landing=name=="player-runway-landing";
    if(standalone && !landing && !sweep && name!="twilight-trench-run" && name!="sunset-strike")
        throw std::runtime_error("unknown mission");
    Roms rom;
    if(!rom.load_aburner2())throw std::runtime_error("ROM load failed");
    const bool loose=landing || name=="canyon-combat" || name=="twilight-trench-run";
    const auto path=loose ? name+".json" : std::string("packs/")+(miss?"carrier-recovery":name);
    auto package=Frontend::load_stage_package("assets/custom_stages/"+path,{});
    if(!standalone)verify_poses(*package);
    GameSession game(rom);
    game.start_custom_stage(package->definition);
    if(name=="urban-trench"){
        using Art=Presentation::SpriteArtSelection;
        struct Scene {
            std::vector<Art> selected;
            void enemy_aircraft(std::span<const Art> art){selected.assign(art.begin(),art.end());}
        } scene;
        const std::vector<Art> global={{0x1d270,{}},{0x1d270,1},{0x11530,{}}};
        Frontend::configure_stage_art(scene,global,game.custom_stage_definition());
        if(scene.selected!=std::vector<Art>{global.back()})
            throw std::runtime_error("global artwork obscures stage facade or loses unrelated HD art");
        const unsigned installed[]={0x1d270};
        Frontend::configure_stage_art(scene,global,game.custom_stage_definition(),installed);
        if(scene.selected!=global)throw std::runtime_error("uploaded custom facade missing from HD scene");
        Frontend::configure_stage_art(scene,global,nullptr);
        if(scene.selected!=global)throw std::runtime_error("stage art leaked into arcade");
    }
    game.set_dip_switches({255,255,0xdd});
    for(unsigned f=0;f<600;++f){
        GameControls input;
        input.coin=f>=360 && f<372;
        input.start=f>=420 && f<432;
        game.advance(input);
        game.take_audio();
    }
    game.enter_custom_stage();
    game.set_interactive_carrier(true);
    if(standalone){
        if(!game.custom_stage_in_slot())throw std::runtime_error("stage entry failed");
        for(int f=0;f<3000;++f){
            GameControls input;
            input.throttle=1;
            if(!landing){
                input.stick_x=sweep ? (std::sin(f*.038)>0?1:-1) : 0;
                input.stick_y=sweep ? std::cos(f*.056) : 1;
                input.cannon=true;
                input.missile=f%12<5;
            }
            if(!game.advance(input))throw std::runtime_error("unexpected pause");
            game.take_audio();
            const auto status=game.run_status();
            if(!status.lives || status.mode!=16)throw std::runtime_error("lost play before stage exit");
            if(game.custom_stage_in_slot())continue;
            const auto* controller=game.custom_stage_controller();
            if(landing && (!controller || controller->phase!=CustomStage::InteractiveController::Phase::rollout))
                throw std::runtime_error("missing runway rollout");
            std::cout<<name<<" exited at input "<<f<<" with "<<status.lives<<" lives\n";
            return 0;
        }
        throw std::runtime_error("standalone stage timed out");
    }
    M::Run run;
    run.begin(index,true,game.run_status().lives);
    for(int f=0;f<10000;++f){
        if(!game.advance(flight(index,f,game,miss)))throw std::runtime_error("unexpected pause");
        game.take_audio();
        if(!run.observe(game))continue;
        std::cout<<name<<" at input "<<f<<": "<<run.detail<<" "<<run.result.label()<<std::endl;
        if(miss ? (run.result.rank || game.rearm_hud().grade!=Rearm::Grade::crash) : !run.result.rank)
            throw std::runtime_error("unexpected mission outcome");
        if(run.next()!=(!miss && index+1<M::count) || run.observe(game))
            throw std::runtime_error("wrong campaign progression or duplicate result");
        if(!miss && index==M::carrier && (run.result.rank!=3 || game.custom_stage_in_slot()))
            throw std::runtime_error("expected a perfect trap followed by departure");
        return 0;
    }
    throw std::runtime_error("no result within 10000 inputs");
}catch(const std::exception& error){
    std::cerr<<error.what()<<std::endl;
    return 1;
}
