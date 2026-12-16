#include "frontend/missions.hpp"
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

int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("expected a mission folder name");
    const std::string name=argv[1];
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
    game.set_interactive_rearm(true);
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
