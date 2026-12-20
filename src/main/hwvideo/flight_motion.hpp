#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Presentation {

struct CameraPose {
    int x{}, y{};
    uint8_t roll{};
    uint16_t mode{}, stage{}, airspeed{};
};

struct AircraftPose {
    float x{}, y{};
    bool present{}, clear{}, authored{};
};

struct FlightPose {
    static constexpr int aircraft_margin=12;
    CameraPose camera;
    AircraftPose aircraft;
};

struct FlightMotion {
    float camera_x{}, camera_y{}, camera_angle{};
    float aircraft_x{}, aircraft_y{};
    float remaining{};
    bool camera_moving() const {return camera_x || camera_y || camera_angle;}
    bool aircraft_moving() const {return aircraft_x || aircraft_y;}
};

class FlightInterpolation {
public:
    void reset(){continuous=false;have_current=false;}

    void publish(uint64_t frame,Presentation::FlightPose pose){
        if(have_current && frame==current_frame)return;
        continuous=have_current && frame>current_frame && frame-current_frame==1;
        previous=current;current=pose;current_frame=frame;have_current=true;
    }

    FlightMotion sample(double phase) const {
        if(!continuous || current.camera.mode!=0x10 || previous.camera.mode!=0x10 ||
           current.camera.stage!=previous.camera.stage ||
           !current.aircraft.present || !previous.aircraft.present)return {};
        const float remaining=float(1-std::clamp(phase,0.0,1.0));
        const int dx=previous.camera.x-current.camera.x,dy=previous.camera.y-current.camera.y;
        const int roll=((int(previous.camera.roll)-int(current.camera.roll)+128)&255)-128;
        // Large jumps indicate a discontinuous projection (cut, reset or snap).
        if(std::abs(dx)>24 || std::abs(dy)>24 || std::abs(roll)>16 ||
           std::abs(current.camera.x)>320 || std::abs(current.camera.y)>224)return {};
        FlightMotion result{dx*remaining,dy*remaining,-roll*(360.f/256.f)*remaining};
        result.remaining=remaining;
        const float ax=previous.aircraft.x-current.aircraft.x,ay=previous.aircraft.y-current.aircraft.y;
        if(current.aircraft.clear && previous.aircraft.clear &&
           std::abs(ax)<=Presentation::FlightPose::aircraft_margin && std::abs(ay)<=Presentation::FlightPose::aircraft_margin){
            result.aircraft_x=ax*remaining;result.aircraft_y=ay*remaining;
        }
        return result;
    }

private:
    Presentation::FlightPose previous{},current{};
    uint64_t current_frame{};
    bool have_current{},continuous{};
};

}
