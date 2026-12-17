#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <time.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Frontend {
// Optional bounded diagnostics. Keep all samples in memory during play so
// filesystem writes cannot manufacture the stalls being measured.
class FrameTimings {
public:
    // Sequential wall-clock intervals complement the existing nested
    // profile counters. In particular the pre-present sleep is part of work_ms.
    enum class Segment { events, input, simulation, prepare, composite, hd, overlays, display_wait, count };
    using Segments=std::array<double,static_cast<size_t>(Segment::count)>;
    using Phases=std::array<double,10>; // board, scene, filter, shader, present, scene subphases, audio submission
    explicit FrameTimings(const char* path,unsigned frames):path(path?path:""),
        frequency(double(SDL_GetPerformanceFrequency())),capacity(std::min(frames?frames:36000u,36000u)) {
        if(!this->path.empty())rows.reserve(capacity);
    }
    ~FrameTimings() {
        if(path.empty())return;
        try {
            const std::filesystem::path destination(std::u8string(path.begin(),path.end()));
            std::ofstream out(destination);
            out<<"frame,paused,total_ms,work_ms,pacing_ms,gap_ms,board_ms,scene_ms,filter_ms,shader_ms,present_ms,scene_setup_ms,ground_ms,scene_sprite_ms,flatten_ms,audio_ms,thread_cycles,processor_begin,processor_end,events_ms,input_ms,simulation_ms,prepare_ms,composite_ms,hd_ms,overlays_ms,display_wait_ms,work_cpu_ms\n"<<std::fixed<<std::setprecision(6);
            for(const auto& row:rows) {
                out<<row.frame<<','<<row.paused<<','<<row.total<<','<<row.work<<','<<row.pacing<<','<<row.gap;
                for(auto value:row.phases)out<<','<<value;
                out<<','<<row.cycles<<','<<row.processor_begin<<','<<row.processor_end;
                for(auto value:row.segments)out<<','<<value;
                out<<','<<row.work_cpu<<'\n';
            }
            if(!out)SDL_Log("Frame timing trace could not be saved: %s",path.c_str());
        }catch(const std::exception& error){SDL_Log("Frame timing trace: %s",error.what());}
    }
    bool enabled()const{return !path.empty()&&rows.size()<capacity;}
    void begin(Phases phases) {
        if(!enabled())return;
        segments={};cpu_start=thread_ms();work_cpu=0;
        before=phases;mark=start=SDL_GetPerformanceCounter();cycles=thread_cycles();processor=processor_number();
    }
    void end_segment(Segment segment,uint64_t now=0){
        if(!enabled())return;
        if(!now)now=SDL_GetPerformanceCounter();
        segments[static_cast<size_t>(segment)]=(now-mark)*1000.0/frequency;
        mark=now;
    }
    void end_work(){
        if(enabled())work_cpu=std::max(0.,thread_ms()-cpu_start);
    }
    void finish(uint64_t frame,bool paused,uint64_t work_end,uint64_t paced_end,Phases phases) {
        if(!enabled())return;
        const auto prior_end=last_end?last_end:start;last_end=paced_end;
        for(unsigned i=0;i<phases.size();++i){phases[i]-=before[i];if(phases[i]<0)return;}
        rows.push_back({frame,paused,(paced_end-prior_end)*1000.0/frequency,(work_end-start)*1000.0/frequency,
            (paced_end-work_end)*1000.0/frequency,(start-prior_end)*1000.0/frequency,phases,thread_cycles()-cycles,processor,processor_number(),segments,work_cpu});
    }
private:
    struct Row {uint64_t frame;bool paused;double total,work,pacing,gap;Phases phases;uint64_t cycles;unsigned processor_begin,processor_end;Segments segments;double work_cpu;};
    Segments segments{};
    uint64_t mark{};
    double cpu_start{},work_cpu{};
    static double thread_ms(){
#ifdef __APPLE__
        timespec time{};
        if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&time)==0)return time.tv_sec*1000.+time.tv_nsec*1e-6;
#endif
        return 0;
    }
    std::string path;double frequency;unsigned capacity;std::vector<Row> rows;
    Phases before{};uint64_t start{},cycles{},last_end{};unsigned processor{};
    static uint64_t thread_cycles(){
#ifdef _WIN32
        ULONG64 result{};QueryThreadCycleTime(GetCurrentThread(),&result);return result;
#else
        return 0;
#endif
    }
    static unsigned processor_number(){
#ifdef _WIN32
        return GetCurrentProcessorNumber();
#else
        return unsigned(-1);
#endif
    }
};
}
