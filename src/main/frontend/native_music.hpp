#pragma once
#include <SDL3/SDL.h>
#include "frontend/music_settings.hpp"
#include "frontend/music_decoder.hpp"
#include "frontend/audio_output.hpp"
#include "frontend/flight_sound.hpp"
#include "frontend/flight_mix.hpp"
#include "engine/xboard_game.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <map>

namespace Frontend {
// File work is isolated from board execution and device playback. A decoded
// file is immutable, so menu preview and active music can safely share it.
class NativeMusic {
public:
    // Mastered files need headroom alongside the quieter arcade effects.
    // Presentation-only -12 dB baseline; user gains still range from 0 to 100%.
    static constexpr float replacement_gain=.25f;
    AudioOutput* output{};
    MusicSettings settings;std::vector<std::string> files;std::string notice;
    explicit NativeMusic(std::string config,std::filesystem::path folder="soundtrack")
        :settings(load_music_settings(config)),config(std::move(config)),folder(std::filesystem::absolute(folder)),worker([this]{decode_jobs();}) {
        refresh();for(const auto& file:settings.files)if(!file.empty())request(file);
    }
    ~NativeMusic(){stop_preview();{std::lock_guard lock(mutex);stopping=true;}wake.notify_one();worker.join();}
    NativeMusic(const NativeMusic&)=delete;
    void refresh() {
        files=soundtrack_files(folder);candidate=-1;
        {std::lock_guard lock(mutex);for(auto it=cache.begin();it!=cache.end();) {
            std::error_code ec;auto stamp=std::filesystem::last_write_time(folder/it->first,ec);
            if(it->second.done && (ec || !it->second.data || stamp!=it->second.stamp))it=cache.erase(it);else ++it;
        }}
        for(const auto& file:settings.files)if(!file.empty())request(file);
        if(files.empty())notice="ADD WAV/FLAC TO SOUNDTRACK";
    }
    void volume(bool effects,int delta){auto& v=effects?settings.effects:settings.music;v=std::clamp(v+delta*5,0,100);save();}
    void track_volume(unsigned track,int delta){settings.track_volume[track]=std::clamp(settings.track_volume[track]+delta*5,0,100);save();}
    void defaults(){settings.music=settings.effects=100;settings.track_volume.fill(100);save();}
    void originals(){settings.files.fill({});pending=candidate=-1;mapping_dirty=true;stop_preview();save();}
    std::string selection(unsigned track)const{const auto& f=pending==int(track)?pending_file:settings.files[track];return f.empty()?"ORIGINAL":f;}
    void cycle(unsigned track,int delta) {
        const auto& current=candidate==int(track)?pending_file:settings.files[track];
        int i=0;for(unsigned j=0;j<files.size();++j)if(files[j]==current)i=int(j)+1;
        i=(i+int(files.size())+1+delta)%(int(files.size())+1);
        stop_preview();
        if(!i){pending=candidate=-1;settings.files[track].clear();if(active==int(track))mapping_dirty=true;save();return;}
        pending=candidate=int(track);pending_file=files[i-1];request(pending_file);poll();
    }
    void poll() {
        if(pending<0) {
            std::lock_guard lock(mutex);
            if(notice=="LOADING MUSIC FILE" && std::all_of(cache.begin(),cache.end(),[](const auto& item){return item.second.done;}))notice="MUSIC FILES READY";
            return;
        }
        std::lock_guard lock(mutex);const auto it=cache.find(pending_file);if(it==cache.end() || !it->second.done)return;
        if(it->second.data){settings.files[pending]=pending_file;if(active==pending)mapping_dirty=true;pending=-1;save();}
        else {notice=it->second.error;pending=-1;}
    }
    void preview(unsigned track) {
        stop_preview();const auto file=pending==int(track)?pending_file:settings.files[track];if(file.empty()){notice="ORIGINAL PLAYS IN GAME";return;}
        preview_data=lookup(file);if(!preview_data){request(file);notice="FILE NOT READY FOR PREVIEW";return;}
        if(output){preview_track=int(track);preview_cursor=0;notice="PREVIEWING - SPACE TO STOP";output->clear();return;}
        SDL_AudioSpec spec{SDL_AUDIO_F32,2,48000};preview_stream=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
        if(!preview_stream || !SDL_ResumeAudioStreamDevice(preview_stream)){stop_preview();notice="PREVIEW AUDIO UNAVAILABLE";return;}
        preview_track=int(track);preview_cursor=0;notice="PREVIEWING - SPACE TO STOP";
    }
    bool previewing()const{return preview_stream!=nullptr || (output && bool(preview_data));}
    int previewing_track()const{return previewing()?preview_track:-1;}
    void stop_preview(){if(output && preview_data)output->clear();if(preview_stream){SDL_DestroyAudioStream(preview_stream);notice="PREVIEW STOPPED";}preview_stream=nullptr;preview_data.reset();}
    void update_preview() {
        if(output && preview_data){
            if(preview_cursor>=preview_data->stereo.size()){if(output->drained())stop_preview();return;}
            const auto count=std::min<size_t>(1920,preview_data->stereo.size()-preview_cursor);
            const float gain=replacement_gain*settings.music*settings.track_volume[preview_track]/10000.f;
            AudioPacket packet;packet.streams[0].pcm.reserve(count);for(size_t i=0;i<count;++i)packet.streams[0].pcm.push_back(XBoardSpeaker::pcm(preview_data->stereo[preview_cursor+i]*gain));packet.original=packet.streams[0].pcm;
            output->submit(std::move(packet),true);preview_cursor+=count;return;
        }
        if(!preview_stream)return;
        SDL_SetAudioStreamGain(preview_stream,replacement_gain*settings.music*settings.track_volume[preview_track]/10000.f);
        const int queued=SDL_GetAudioStreamQueued(preview_stream);if(queued<0){stop_preview();return;}if(queued>48000/10*8)return;
        if(preview_cursor>=preview_data->stereo.size()){if(!queued)stop_preview();return;}
        const auto count=std::min<size_t>(1920,preview_data->stereo.size()-preview_cursor);
        if(!SDL_PutAudioStreamData(preview_stream,preview_data->stereo.data()+preview_cursor,int(count*sizeof(float)))){stop_preview();notice="PREVIEW PLAYBACK FAILED";return;}
        preview_cursor+=count;
    }
    // A custom stage's own track replaces whatever its slot would play. It is
    // separate from the saved per-song mappings and never written to settings.
    void set_stage_music(std::shared_ptr<const DecodedMusic> music){
        if(music==stage_music)return;
        stage_music=std::move(music);mapping_dirty=true;
    }
    void restarted(){reflections={};priority={};synth={};flight={};active=-1;active_file.reset();cursor=0;events.clear();playing=replacement=mapping_dirty=false;fade=1;music_gain=effects_gain=1;stop_preview();}
    std::vector<int16_t> mix(std::vector<int16_t> original,std::vector<XBoardGame::AudioPresentation> chunks,ObjectAudio::Flight next={}) {
        poll();
        // Menu edits affect the current frontend source on resume, without
        // issuing a sound command or restarting the native sequencer.
        if(mapping_dirty) {
            mapping_dirty=false;
            if(playing && active>=0) {
                active_file=stage_music?stage_music:settings.files[active].empty()?nullptr:lookup(settings.files[active]);
                replacement=bool(active_file);cursor=0;
            }
        }
        AudioPacket packet;
        // The positional pair already consists of the board's left and right
        // channels. Keep their full level in headphones before HRTF filtering.
        const float positional_pair_gain=output&&output->settings.profile==AudioProfile::headphones?1.f:.707106781f;
        const bool spatial=output&&output->settings.profile!=AudioProfile::original;
        const bool dynamic=spatial&&output->settings.dynamic_mix;
        const bool alert=dynamic&&settings.effects>0&&ThreatMix::warning(flight);
        if(!dynamic)priority={};
        const auto space=spatial&&output->settings.acoustics?flight.space:ObjectAudio::Space::dry;
        reflections[0].select(space,62500);
        reflections[1].select(space,31250);
        const bool enhanced=spatial&&
            (output->settings.engine||output->settings.flybys||output->settings.missiles||output->settings.carrier);
        const float rear_gain=output&&output->settings.profile==AudioProfile::headphones&&output->settings.quiet_rear?.5f:1.f;
        if(!enhanced)synth={};
        size_t out=0;
        for(auto& chunk:chunks) {
            duck.resize(chunk.music.size());
            std::vector<float> native_music_envelope;native_music_envelope.reserve(chunk.music.size());
            const bool raw_music=!chunk.spatial[0].music.empty();
            std::vector<float> effects_envelope;effects_envelope.reserve(chunk.music.size());
            for(auto e:chunk.events)events.push_back(e);
            for(size_t i=0;i<chunk.music.size();++i) {
                const auto sample=chunk.first+i;
                while(!events.empty() && sample>=event_sample(events.front().ns)) {event(events.front());events.pop_front();}
                const auto track_gain=active>=0?settings.track_volume[active]/100.f:1.f;
                const float target_music=settings.music/100.f*track_gain,target_effects=settings.effects/100.f;
                // 10 ms frontend gain transition, independent of native clocks.
                music_gain+=std::clamp(target_music-music_gain,-1.f/480,1.f/480);
                effects_gain+=std::clamp(target_effects-effects_gain,-1.f/480,1.f/480);
                duck[i]=dynamic?priority.tick(alert):0;
                const float spatial_music=music_gain*(1-.48f*duck[i]);
                effects_envelope.push_back(effects_gain);native_music_envelope.push_back(replacement?0:spatial_music);
                const bool identity=!replacement && music_gain==1 && effects_gain==1 && target_music==1 && target_effects==1;
                for(unsigned ch=0;ch<2;++ch) {
                    float music=chunk.music[i][ch];
                    if(replacement)music=playing&&active_file?active_file->stereo[cursor+ch]*fade*replacement_gain:0;
                    if(output)packet.streams[0].pcm.push_back(raw_music&&!replacement?0:XBoardSpeaker::pcm(std::clamp(music*spatial_music,-1.f,1.f)));
                    if(out<original.size() && !identity)original[out]=XBoardSpeaker::pcm(std::clamp(music*music_gain+chunk.effects[i][ch]*effects_gain,-1.f,1.f));
                    ++out;
                }
                if(playing && active_file)cursor=(cursor+2)%active_file->stereo.size();
            }
            if(output && !effects_envelope.empty())for(const auto& block:chunk.spatial){
                const unsigned rate=block.chip?31250:62500;const float chip_gain=block.chip?.35f:.15f;
                for(size_t i=0;i<block.music.size();++i){const auto at=(block.first+i)*48000/rate;const size_t index=at<=chunk.first?0:std::min<size_t>(at-chunk.first,native_music_envelope.size()-1);
                    const float gain=native_music_envelope[index]*chip_gain/32768.f;auto& stream=packet.streams[11+block.chip];stream.rate=rate;stream.pcm.push_back(XBoardSpeaker::pcm(block.music[i].left*gain));stream.pcm.push_back(XBoardSpeaker::pcm(block.music[i].right*gain));}
                const bool add=enhanced&&block.chip==1;
                if(add){
                    layer.resize(block.groups[2].size());
                    for(size_t i=0;i<layer.size();++i){
                        const auto at=(block.first+i)*48000/rate;
                        const size_t index=at<=chunk.first?0:std::min<size_t>(at-chunk.first,duck.size()-1);
                        layer[i].background=1-.62f*duck[index];
                    }
                    synth.render(flight,output->settings.engine,output->settings.flybys,layer,
                                 output->settings.missiles,output->settings.doppler,output->settings.carrier);
                }
                for(unsigned d=0;d<block.objects.size();++d){auto& stream=packet.streams[13+block.chip*ObjectAudio::directions+d];stream.rate=rate;stream.channels=1;
                    for(size_t i=0;i<block.objects[d].size();++i){const auto at=(block.first+i)*48000/rate;
                        const size_t index=at<=chunk.first?0:std::min<size_t>(at-chunk.first,effects_envelope.size()-1);
                        const float native=block.objects[d][i]*effects_envelope[index]*chip_gain/32768.f;
                        const float pass=add&&i<layer.size()?layer[i].pass[d]*effects_envelope[index]:0;
                        stream.pcm.push_back(XBoardSpeaker::pcm(native+pass));}
                }
                for(unsigned g=0;g<3;++g)for(size_t i=0;i<block.groups[g].size();++i){
                    const auto at=(block.first+i)*48000/rate;
                    const size_t index=at<=chunk.first?0:std::min<size_t>(at-chunk.first,effects_envelope.size()-1);
                    const float gain=effects_envelope[index]*chip_gain/32768.f;const auto v=block.groups[g][i];
                    if(g==0){auto& stream=packet.streams[1+block.chip];stream.rate=rate;stream.pcm.push_back(XBoardSpeaker::pcm(v.left*gain));stream.pcm.push_back(XBoardSpeaker::pcm(v.right*gain));}
                    else {
                        std::array<float,2> wet{};
                        if(g==2&&space!=ObjectAudio::Space::dry){
                            const auto front=i<block.groups[1].size()?block.groups[1][i]:XBoardPcm::Sample{};
                            const float send=chip_gain/32768.f;
                            const float engine=add?layer[i].engine:0;
                            wet=reflections[block.chip].process((front.left+v.left)*send+engine,
                                                               (front.right+v.right)*send+engine);
                        }
                        for(unsigned ch=0;ch<2;++ch){
                            auto& stream=packet.streams[3+block.chip*4+(g-1)*2+ch];stream.rate=rate;stream.channels=1;
                            const float engine=add&&g==2?layer[i].engine*effects_envelope[index]:0;
                            const float echo=wet[ch]*effects_envelope[index]*(1-.62f*duck[index]);
                            const float dry=(ch?v.right:v.left)*gain;
                            stream.pcm.push_back(XBoardSpeaker::pcm((dry+engine+echo)*positional_pair_gain*(g==2?rear_gain:1.f)));
                        }
                    }
                }
            }
        }
        // A completed game frame can only steer subsequent audio.
        flight=spatial?next:ObjectAudio::Flight{};
        if(!original.empty() && out!=original.size())throw std::runtime_error("presentation audio frontier mismatch");
        if(output){packet.original=original;output->submit(std::move(packet));}
        return original;
    }
private:
    ThreatMix priority;
    std::array<FlightReflections,2> reflections;
    std::vector<float> duck;
    FlightSound synth;
    ObjectAudio::Flight flight;
    std::vector<FlightSound::Sample> layer;
    struct Entry{std::shared_ptr<const DecodedMusic> data;std::string error;bool done{};uint64_t used{};std::filesystem::file_time_type stamp{};};
    std::string config;std::filesystem::path folder;
    std::mutex mutex;std::condition_variable wake;std::deque<std::string> jobs;std::map<std::string,Entry> cache;
    bool stopping{};uint64_t clock{};std::thread worker;
    int pending=-1,candidate=-1,active=-1;bool playing{},replacement{},mapping_dirty{};std::string pending_file;
    std::shared_ptr<const DecodedMusic> active_file,preview_data,stage_music;size_t cursor{},preview_cursor{};int preview_track{};
    SDL_AudioStream* preview_stream{};float fade=1,music_gain=1,effects_gain=1;std::deque<MusicRouting::Event> events;
    static uint64_t event_sample(uint64_t ns){return ns/1000000000*48000+ns%1000000000*48000/1000000000;}
    void save(){notice=save_music_settings(config,settings)?"AUDIO SETTINGS SAVED":"AUDIO SETTINGS SAVE FAILED";}
    std::shared_ptr<const DecodedMusic> lookup(const std::string& file) {
        std::lock_guard lock(mutex);auto it=cache.find(file);if(it==cache.end() || !it->second.data)return {};it->second.used=++clock;return it->second.data;
    }
    void request(const std::string& file) {
        if(!music_filename(file) || file.empty())return;
        std::lock_guard lock(mutex);auto [it,added]=cache.try_emplace(file);
        if(added){jobs.push_front(file);wake.notify_one();}
        else if(!it->second.done){auto j=std::find(jobs.begin(),jobs.end(),file);if(j!=jobs.end()){jobs.erase(j);jobs.push_front(file);}}
        if(!it->second.done)notice="LOADING MUSIC FILE";
    }
    void decode_jobs() {
        for(;;) {
            std::string file;{std::unique_lock lock(mutex);wake.wait(lock,[&]{return stopping || !jobs.empty();});if(stopping)return;file=jobs.front();jobs.pop_front();}
            std::string error;std::shared_ptr<const DecodedMusic> data;
            std::error_code ec;const auto real=std::filesystem::weakly_canonical(folder/file,ec);
            if(ec || real.parent_path()!=std::filesystem::weakly_canonical(folder,ec))error="MUSIC FILE OUTSIDE SOUNDTRACK";
            else data=decode_music(real.string(),error);
            std::lock_guard lock(mutex);constexpr size_t limit=512ull*1024*1024;
            size_t used=data?data->stereo.size()*sizeof(float):0;for(const auto& [name,item]:cache){(void)name;if(item.data)used+=item.data->stereo.size()*sizeof(float);}
            while(used>limit) {
                auto oldest=cache.end();for(auto it=cache.begin();it!=cache.end();++it)if(it->second.data && it->second.data.use_count()==1 && (oldest==cache.end() || it->second.used<oldest->second.used))oldest=it;
                if(oldest==cache.end()){data.reset();error="MUSIC CACHE FULL";break;}
                used-=oldest->second.data->stereo.size()*sizeof(float);cache.erase(oldest);
            }
            auto& item=cache[file];item.data=std::move(data);item.error=error;item.done=true;item.used=++clock;std::error_code stamp_error;item.stamp=std::filesystem::last_write_time(folder/file,stamp_error);
        }
    }
    void event(const MusicRouting::Event& e) {
        if(e.kind==MusicRouting::Kind::start) {
            active=e.track;cursor=0;fade=1;active_file.reset();playing=true;replacement=false;const auto& file=settings.files[active];
            if(stage_music)active_file=stage_music;
            else if(!file.empty()){active_file=lookup(file);if(!active_file){request(file);notice="MUSIC NOT READY - USING ORIGINAL";}}replacement=bool(active_file);
        } else if(e.kind==MusicRouting::Kind::stop) {playing=false;}
        else fade=e.gain;
    }
};
}
