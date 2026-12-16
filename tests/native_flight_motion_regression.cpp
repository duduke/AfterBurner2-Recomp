#include "frontend/native_flight_motion.hpp"
#include <iostream>
#include <string_view>
#include <vector>

namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

void interpolation(){
    using namespace Presentation;
    Frontend::SpriteMotion sprites;
    PlayerAircraftDraw a{},b{};
    a.motion_key=42;a.x=10;a.y=20;a.width=a.height=10;
    b=a;b.x=18;b.y=22;b.width=14;b.frame_address=15;
    auto scene=[](const PlayerAircraftDraw& d){return PlayerAircraftScene{{&d,1},{}};};
    sprites.publish(0,.5,scene(a),{});
    sprites.publish(1,.5,{},scene(b));
    const auto middle_sprite=sprites.offset(b,0,nullptr);
    require(middle_sprite.x==-5 && middle_sprite.y==-1,"LOD center or priority change lost track");
    Frontend::CameraTransform camera(320,{},FlightMotion{-3,1});
    const auto corrected=sprites.offset(b,0,&camera);
    require(corrected.x==-2 && corrected.y==-2,"camera motion counted twice");
    sprites.publish(1,.25,{},scene(b));
    require(sprites.offset(b,0,nullptr).x==-2.5f,"repeat consumed motion history");
    sprites.publish(2,.5,{},{});sprites.publish(3,.5,scene(a),{});
    require(!sprites.offset(a,0,nullptr).x,"respawn interpolated");
    sprites.publish(5,.5,scene(b),{});
    require(!sprites.offset(b,0,nullptr).x,"skipped frame interpolated");
    a.x=250;sprites.publish(6,.5,scene(a),{});
    require(!sprites.offset(a,0,nullptr).x,"teleport interpolated");
    sprites.reset();sprites.publish(7,.5,scene(b),{});
    require(!sprites.offset(b,0,nullptr).x,"reset retained sprite motion");
    FlightInterpolation motion;
    FlightPose before{{2,4,255,0x10},{100,90,true,true,false}};
    FlightPose after{{6,2,1,0x10},{104,82,true,true,true}};
    motion.publish(10,before);
    require(!motion.sample(.5).camera_moving(),"first flight pose was interpolated");
    motion.publish(11,after);
    const auto middle=motion.sample(.5);
    require(middle.camera_x==-2 && middle.camera_y==1 && middle.camera_angle==360.f/256 &&
        middle.aircraft_x==-2 && middle.aircraft_y==4,"midpoint or roll wrap is wrong");
    require(!motion.sample(1).camera_moving() && !motion.sample(1).aircraft_moving(),"endpoint moved past the completed scene");
    motion.publish(11,{});
    require(motion.sample(.5).aircraft_moving(),"redraw consumed a flight pose");
    motion.publish(13,before);
    require(!motion.sample(.5).camera_moving(),"frame gap retained stale camera history");
    after.aircraft.clear=false;motion.publish(14,after);
    require(motion.sample(.5).camera_moving() && !motion.sample(.5).aircraft_moving(),"aircraft crossed its occlusion guard");
    before.camera.x+=30;motion.publish(15,before);
    require(!motion.sample(.5).camera_moving(),"camera cut was interpolated");
    motion.reset();motion.publish(16,after);
    require(!motion.sample(.5).camera_moving(),"reset retained interpolation history");
    before.camera.x-=30;before.camera.mode=0;
    motion.publish(17,before);
    require(!motion.sample(.5).camera_moving(),"non-flight scene was interpolated");
    before.camera.mode=0x10;
    motion.publish(18,before);
    after.camera.stage=1;motion.publish(19,after);
    require(!motion.sample(.5).camera_moving(),"transition between stages was interpolated");
}

void rendered_motion(bool gpu){
    require(SDL_Init(SDL_INIT_VIDEO),SDL_GetError());
    auto surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(640,448,SDL_PIXELFORMAT_ARGB8888),SDL_DestroySurface);
    auto window=std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)>(
        gpu?SDL_CreateWindow("Flight motion regression",640,448,SDL_WINDOW_HIDDEN):nullptr,SDL_DestroyWindow);
    auto device=std::unique_ptr<SDL_GPUDevice,decltype(&SDL_DestroyGPUDevice)>(
        gpu?SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL|SDL_GPU_SHADERFORMAT_SPIRV,false,nullptr):nullptr,SDL_DestroyGPUDevice);
    require(!gpu || (window && device),SDL_GetError());
    auto renderer=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>(
        gpu?SDL_CreateGPURenderer(device.get(),window.get()):SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    require(bool(renderer),SDL_GetError());
    auto* r=renderer.get();
    require(SDL_SetRenderScale(r,2,2),SDL_GetError());
    auto camera=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>(
        SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,320,224),SDL_DestroyTexture);
    const auto green=SDL_MapSurfaceRGB(surface.get(),0,255,0),blue=SDL_MapSurfaceRGB(surface.get(),0,0,255);
    const auto red=SDL_MapSurfaceRGB(surface.get(),255,0,0),white=SDL_MapSurfaceRGB(surface.get(),255,255,255);
    std::vector<uint32_t> scene(320*224,blue),aircraft(320*224);
    for(unsigned y=0;y<224;++y)std::fill_n(scene.begin()+y*320,100,green);
    for(unsigned y=100;y<104;++y)std::fill_n(aircraft.begin()+y*320+140,4,red);
    require(camera && SDL_SetTextureScaleMode(camera.get(),SDL_SCALEMODE_NEAREST) &&
        SDL_UpdateTexture(camera.get(),nullptr,scene.data(),320*4),SDL_GetError());
    require(SDL_SetRenderDrawColor(r,0,0,0,255) && SDL_RenderClear(r),SDL_GetError());
    const Presentation::FlightMotion half{2,0,0,-.5f,0};
    require(Frontend::draw_camera(r,camera.get(),320,{},half),SDL_GetError());
    Frontend::OriginalAircraftLayer plane;
    plane.draw(r,aircraft,320,1,half);
    const SDL_FRect hud{8,8,2,2};
    require(SDL_SetRenderDrawColor(r,255,255,255,255) && SDL_RenderFillRect(r,&hud),SDL_GetError());
    auto capture=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>(SDL_RenderReadPixels(r,nullptr),SDL_DestroySurface);
    require(bool(capture),SDL_GetError());
    auto image=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>(
        SDL_ConvertSurface(capture.get(),SDL_PIXELFORMAT_ARGB8888),SDL_DestroySurface);
    require(bool(image),SDL_GetError());
    const auto pixel=[&](unsigned x,unsigned y){return reinterpret_cast<const uint32_t*>(
        static_cast<const uint8_t*>(image->pixels)+y*image->pitch)[x];};
    require(pixel(0,20)==green && pixel(202,20)==green && pixel(205,20)==blue,"camera translation or edge fill lost colors");
    require(pixel(279,200)==red && pixel(278,200)==blue && pixel(287,200)==blue,"aircraft did not shift a fractional logical pixel");
    require(pixel(16,16)==white && pixel(15,16)==green,"HUD moved with the camera or aircraft");
    std::cout<<"Flight interpolation ("<<SDL_GetRendererName(r)<<"): camera/aircraft midpoint, wrap, cuts, occlusion and output pixel placement passed\n";
}
}

int main(int argc,char** argv)try{
    interpolation();rendered_motion(argc==2 && std::string_view(argv[1])=="--gpu");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
