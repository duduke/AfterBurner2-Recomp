#pragma once
#include <algorithm>
#include <cmath>

namespace Frontend {
// Host presentation only: no emulated clocks, frame skips or input batches.
// Retain ordinary driver stalls long enough to repay their elapsed time;
// still bound catch-up after suspension or a debugger stop.
class FramePacing {
public:
    explicit FramePacing(double period):period(period){}
    void reset(){accumulated=0;}
    void elapsed(double seconds){accumulated=std::min(period*16.0,accumulated+seconds);}
    double delay(double since_last_counter=0)const{return std::max(0.0,period-accumulated-since_last_counter);}
    void waited(double seconds){accumulated+=seconds;}
    void presented(){accumulated-=period;}
private:
    double period,accumulated{};
};

// Independent host deadlines for board steps and presentation. Presentation
// drops stale slots, while board debt is repaid one step at a time.
class PresentationPacing {
public:
    static constexpr double rate=120;
    explicit PresentationPacing(double board_period):board_period(board_period){}
    void reset(double now){next_board=next_display=now;}
    bool board_due(double now){
        if(now<next_board)return false;
        next_board=std::max(next_board,now-15*board_period)+board_period;
        return true;
    }
    bool display_due(double now){
        if(now<next_display)return false;
        next_display+=(std::floor((now-next_display)*rate)+1)/rate;
        // Division can round an expired slot back to exactly now.
        if(next_display<=now)next_display+=1/rate;
        return true;
    }
    double next_deadline() const {return std::min(next_board,next_display);}
    double board_phase(double now) const {return std::clamp(1+(now-next_board)/board_period,0.0,1.0);}
private:
    double board_period,next_board{},next_display{};
};
}
