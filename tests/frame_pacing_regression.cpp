#include "frontend/frame_pacing.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main()try{
    constexpr double tick=.016768;
    unsigned comparisons=0;
    for(unsigned scenario=0;scenario<4;++scenario){
        Frontend::FramePacing pacing(tick);double now=0;
        for(unsigned frame=0;frame<1000;++frame){
            double work=.012;
            if(frame%160==50)work=scenario==0?.080:scenario==1?.150:.060;
            if(scenario>=2&&frame%160==51)work=.050;
            const double target=(frame+1)*tick;
            now+=work;pacing.elapsed(work);
            const double expected=std::max(0.0,target-now);
            require(std::abs(pacing.delay()-expected)<1e-10,"frame pacing discarded ordinary deadline debt");
            const double wait=pacing.delay()+(scenario==3&&frame%37==0&&frame<980?.003:0);
            now+=wait;pacing.waited(wait);pacing.presented();++comparisons;
        }
        require(std::abs(now-1000*tick)<1e-10,"frame pacing permanently slowed simulation/audio supply");
    }
    Frontend::FramePacing pacing(tick);pacing.elapsed(10);
    unsigned unpaced=0;
    while(pacing.delay()==0&&unpaced<1000){pacing.presented();pacing.elapsed(0);++unpaced;}
    require(unpaced<=16&&unpaced>=15,"frame pacing suspension catch-up is unbounded");
    pacing.elapsed(.1);pacing.reset();
    require(pacing.delay()==tick,"frame pacing reset retained debt");

    Frontend::PresentationPacing presentation(tick);
    require(presentation.supported_rate(120,59.94f)==60 && presentation.supported_rate(120,90)==90 &&
            presentation.supported_rate(120,0)==120 && presentation.supported_rate(60,50)==0 &&
            presentation.supported_rate(0,120)==0,"unsupported display fallback");
    for(unsigned hz:{60u,90u,120u}){
        presentation.set_rate(hz);presentation.reset(0);
        unsigned boards=0,displays=0;
        while(presentation.next_deadline()<9.99999){
            const double now=presentation.next_deadline();
            boards+=presentation.board_due(now);
            displays+=presentation.display_due(now);
            require(presentation.next_deadline()>now,"presentation deadline stuck");
        }
        require(boards==597 && displays==hz*10,"rate selection changed arcade or display cadence");
    }
    presentation.reset(0);
    unsigned board_frames=0,display_frames=0;
    while(presentation.next_deadline()<9.999999){
        const double deadline=presentation.next_deadline();
        board_frames+=presentation.board_due(deadline);
        display_frames+=presentation.display_due(deadline);
        require(presentation.next_deadline()>deadline,"prototype did not advance its deadline");
    }
    require(board_frames==597 && display_frames==1200,"prototype changed board or display cadence");
    require(presentation.display_due(20) && !presentation.display_due(20),"prototype replayed stale display slots");
    unsigned catchup=0;
    while(presentation.board_due(20) && catchup<1000)++catchup;
    require(catchup>=15 && catchup<=16,"prototype board catch-up was not bounded");
    presentation.reset(25);
    require(presentation.board_due(25) && presentation.display_due(25) && presentation.next_deadline()>25,
            "prototype retained deadlines across a reset");
    presentation.reset(0);
    require(presentation.display_due(1.025) && !presentation.display_due(1.025),
            "prototype replayed a rounded display boundary");
    std::cout<<"Frame pacing: "<<comparisons<<" absolute-deadline comparisons, repeated 60/80/150 ms stalls, wait overshoot, bounded suspension, reset and independent 120 Hz cadence passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
