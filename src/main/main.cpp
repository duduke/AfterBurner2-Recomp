// AfterBurner2-Recomp
//
// Application entry point for the literal joint X-Board host.
// Physical frame/CPU/device clocks are independent of display refresh.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <iostream>
#include <charconv>
#include <string_view>
#include <string>
#include <vector>
#include <random>
#include <set>
#include <tuple>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <utility>
#include <cstdlib>
#include "roms.hpp"
#include "hwvideo/hwpalette.hpp"
#include "hwvideo/hwroad.hpp"
#include "hwvideo/hwsprites.hpp"
#include "hwvideo/hwtiles.hpp"
#include "hwvideo/screen.hpp"
#include "engine/game_session.hpp"
#include "engine/physical_recording.hpp"
#include "frontend/native_menu.hpp"
#include "frontend/rearm_hud.hpp"
#include "frontend/native_practice.hpp"
#include "hwvideo/wide_scene.hpp"
#include "frontend/gpu_sprite_filter.hpp"
#include "frontend/native_hud.hpp"
#include "frontend/native_crt.hpp"
#include "frontend/native_slang.hpp"
#include "frontend/native_metal_sprite_filter.hpp"
#include "frontend/native_vulkan_sprite_filter.hpp"
#include "frontend/native_player_aircraft.hpp"
#include "frontend/bundled_aircraft.hpp"
#include "frontend/native_flight_effects.hpp"
#include "frontend/controller_database.hpp"
#include "frontend/native_rom_picker.hpp"
#include "frontend/native_touch.hpp"
#include "frontend/custom_stage_hud.hpp"
#include "frontend/native_custom_stage.hpp"
#include "frontend/native_environment_art.hpp"
#include "frontend/frame_timings.hpp"
#include "frontend/frame_pacing.hpp"
#ifdef SDL_PLATFORM_ANDROID
#include "frontend/android_content_import.hpp"
#endif

namespace
{
    // One outstanding custom stage file/folder dialog. Replies can arrive on
    // another thread, so the result is held here until the main loop collects it.
    enum class StageDialogKind {stage_path,assets_path,replay_folder};
    struct StageDialogReply {StageDialogKind kind{};std::string path,error;bool cancelled{};};
    struct StageDialogState {
        std::mutex mutex;
        bool active{};
        StageDialogKind kind{};
        std::optional<StageDialogReply> reply;
    };
    void SDLCALL stage_dialog_result(void* userdata,const char* const* files,int) {
        std::unique_ptr<std::weak_ptr<StageDialogState>> request(static_cast<std::weak_ptr<StageDialogState>*>(userdata));
        auto state=request->lock();if(!state)return;
        std::lock_guard lock(state->mutex);
        StageDialogReply reply;reply.kind=state->kind;
        if(!files){reply.error=SDL_GetError();if(reply.error.empty())reply.error="File dialog unavailable";}
        else if(!files[0])reply.cancelled=true;
        else reply.path=files[0];
        state->active=false;state->reply=std::move(reply);
    }
    constexpr int SCREEN_WIDTH = GameSession::width;
    constexpr int SCREEN_HEIGHT = GameSession::height;
    constexpr unsigned PRESENTATION_FRAMES_IN_FLIGHT = 3;

    struct FileDialogReply {std::string path,error;bool cancelled{};};
    struct FileDialogState {
        std::mutex mutex;
        bool active{};
        std::optional<FileDialogReply> reply;
    };
    struct FileDialogRequest {
        std::weak_ptr<FileDialogState> state;
        std::string initial_path;
    };
    void SDLCALL file_dialog_result(void* userdata,const char* const* files,int) {
        std::unique_ptr<FileDialogRequest> request(static_cast<FileDialogRequest*>(userdata));
        auto state=request->state.lock();if(!state)return;
        FileDialogReply reply;
        if(!files){reply.error=SDL_GetError();if(reply.error.empty())reply.error="File dialog unavailable";}
        else if(!files[0])reply.cancelled=true;
        else reply.path=files[0];
        std::lock_guard lock(state->mutex);
        state->active=false;state->reply=std::move(reply);
    }

}

int main(int argc, char** argv)try
{
    unsigned frame_limit = 0;
    unsigned start_stage = 0;
    unsigned practice_start_stage = 0;
    bool shuffle_start = false;
    std::optional<uint32_t> shuffle_seed;
    std::string custom_stage_arg;
    std::vector<std::string> stage_asset_args;
    std::vector<std::string> run_mutators; // --stage-mutators: added to whichever custom stage starts
    std::string stage_sprite_log_path;
    std::string sprite_log_path;
    bool boot_to_flight = false, profile = false,integrated_scene=true;
    bool legacy_1440=false;int rate_override=-1;
    std::string recording_path, rom_source;
    std::string settings_path, menu_preview, frame_preview, hud_atlas, player_aircraft,enemy_aircraft,shader_preset,shader_runtime;
    for (int i=1;i<argc;++i)
    {
        const std::string_view option(argv[i]);
        if (option == "--boot-to-flight") { boot_to_flight=true; continue; }
        if (option == "--profile") { profile=true; continue; }
        if (option == "--display-1440p120") { legacy_1440=true;rate_override=120;continue; }
        if(option=="--presentation-hz" && i+1<argc){
            const std::string_view value(argv[++i]);
            if(value!="0" && value!="60" && value!="90" && value!="120")
                throw std::runtime_error("Presentation rate must be 0, 60, 90 or 120");
            rate_override=std::stoi(std::string(value));continue;
        }
        if(option=="--scene-renderer" && i+1<argc){
            const std::string_view value(argv[++i]);
            if(value!="snapshot"&&value!="integrated")throw std::runtime_error("Scene renderer must be snapshot or integrated");
            integrated_scene=value=="integrated";continue;
        }
        if (option == "--shuffle") { shuffle_start=true; continue; }
        if (option == "--shuffle-seed" && i+1<argc) {
            const std::string_view value(argv[++i]);uint32_t seed;
            const auto result=std::from_chars(value.data(),value.data()+value.size(),seed);
            if(result.ec!=std::errc{} || result.ptr!=value.data()+value.size())
                throw std::runtime_error("Shuffle seed must be an unsigned 32-bit integer");
            shuffle_seed=seed;shuffle_start=true;continue;
        }
        if (option == "--custom-stage" && i+1<argc) { custom_stage_arg=argv[++i]; continue; }
        if (option == "--stage-assets" && i+1<argc) { stage_asset_args.emplace_back(argv[++i]); continue; }
        if (option == "--stage-sprite-log" && i+1<argc) { stage_sprite_log_path=argv[++i]; continue; }
        if (option == "--sprite-log" && i+1<argc) { sprite_log_path=argv[++i]; continue; }
        if (option == "--stage-mutators" && i+1<argc) {
            const std::string list=argv[++i];size_t p=0;
            while(p<=list.size()){const size_t q=std::min(list.find(',',p),list.size());if(q>p)run_mutators.push_back(list.substr(p,q-p));p=q+1;}
            continue;
        }
        if (option == "--roms" && i+1<argc) { rom_source=argv[++i]; continue; }
        if (option == "--record" && i+1<argc) { recording_path=argv[++i]; continue; }
        if (option == "--settings-file" && i+1<argc) { settings_path=argv[++i]; continue; }
        if (option == "--frame-preview" && i+1<argc) { frame_preview=argv[++i]; continue; }
        if (option == "--hud-atlas" && i+1<argc) { hud_atlas=argv[++i]; continue; }
        if (option == "--enemy-aircraft" && i+1<argc) { enemy_aircraft=argv[++i]; continue; }
        if (option == "--player-aircraft" && i+1<argc) { player_aircraft=argv[++i]; continue; }
        if (option == "--shader-preset" && i+1<argc) { shader_preset=argv[++i]; continue; }
        if (option == "--shader-runtime" && i+1<argc) { shader_runtime=argv[++i]; continue; }
        if (option == "--menu-preview" && i+1<argc) { menu_preview=argv[++i]; continue; }
        if ((option != "--frames" && option != "--stage" && option != "--practice-stage") || i+1>=argc)
        { std::cerr << "Usage: afterburner2 [--roms directory|set.zip] [--frames positive-count] [--stage number | --practice-stage number | --shuffle [--shuffle-seed number] | --custom-stage stage.json|folder|pack.zip|preset [--stage-assets folder|pack.zip]... [--stage-mutators night,fog,storm,turbulence,flak_alley,ace_pilots,swarm,afterburner]] [--boot-to-flight] [--record path] [--sprite-log path | --stage-sprite-log path] [--profile] [--display-1440p120] [--presentation-hz 0|60|90|120] [--scene-renderer snapshot|integrated] [--settings-file path] [--hud-atlas image.png] [--player-aircraft image.png|pack.aircraft] [--enemy-aircraft pack.aircraft] [--shader-preset preset.slangp] [--shader-runtime library-path] [--menu-preview image.bmp] [--frame-preview image.bmp --frames count]\n"; return 1; }
        const std::string_view value(argv[++i]);
        auto& count = option == "--stage" ? start_stage : option == "--practice-stage" ? practice_start_stage : frame_limit;
        const auto result = std::from_chars(value.data(), value.data() + value.size(), count);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || !count)
        { std::cerr << (option == "--frames" ? "Frame count" : "Stage") << " must be a positive integer.\n"; return 1; }
    }
    if(!frame_preview.empty() && !frame_limit) throw std::runtime_error("Frame preview requires --frames");
    unsigned simulated_frames = 0;
    if (start_stage && practice_start_stage)
        throw std::runtime_error("Choose either --stage or --practice-stage");
    if(shuffle_start && (start_stage || practice_start_stage || !custom_stage_arg.empty()))
        throw std::runtime_error("Shuffle cannot be combined with selected-stage startup");
    if(!custom_stage_arg.empty() && (start_stage || practice_start_stage))
        throw std::runtime_error("Custom stage cannot be combined with --stage or --practice-stage");
    if(!stage_asset_args.empty() && custom_stage_arg.empty())
        throw std::runtime_error("--stage-assets requires --custom-stage");
    std::ofstream stage_sprite_log;
    CustomStage::SpriteFrameLog stage_sprite_frames;
    if(!sprite_log_path.empty() && !stage_sprite_log_path.empty())
        throw std::runtime_error("Choose either --sprite-log or --stage-sprite-log");
    const bool all_sprites=!sprite_log_path.empty();
    const auto& log_path=all_sprites?sprite_log_path:stage_sprite_log_path;
    if(!log_path.empty()) {
        stage_sprite_log.open(CustomStage::utf8_path(log_path),std::ios::trunc);
        if(!stage_sprite_log)throw std::runtime_error("Cannot write sprite log: "+log_path);
        stage_sprite_log<<"frame,palette,width,height,first_seen_frame\n";
    }
    if (!recording_path.empty() && (start_stage || practice_start_stage || shuffle_start || !custom_stage_arg.empty()))
        throw std::runtime_error("Natural recording requires normal cold boot without selected-stage startup");
#ifdef SDL_PLATFORM_ANDROID
    // SDL's resizable window otherwise permits portrait despite the manifest.
    SDL_SetHint(SDL_HINT_ORIENTATIONS,"LandscapeLeft LandscapeRight");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK))
    {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }
#ifdef SDL_PLATFORM_ANDROID
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON,"1");
#endif

    if (settings_path.empty()) {
        if (char* path=SDL_GetPrefPath("AfterBurner2-Recomp","AfterBurner2")) {
            settings_path=std::string(path)+"settings.cfg"; SDL_free(path);
        }
#ifdef SDL_PLATFORM_ANDROID
        if(settings_path.empty())throw std::runtime_error("Private application storage unavailable");
#endif
    }
    const auto saved_rom_path = settings_path.empty() ? std::string{} : settings_path + ".roms";
    bool roms_loaded = false;
    if (!rom_source.empty()) {
        RomLoader::set_source(rom_source);
        roms_loaded = roms.load_aburner2();
    } else {
        roms_loaded = roms.load_aburner2();
        if (!roms_loaded && !saved_rom_path.empty()) {
            std::ifstream saved(saved_rom_path);
            if (std::getline(saved, rom_source) && !rom_source.empty()) {
                RomLoader::set_source(rom_source);
                roms_loaded = roms.load_aburner2();
            }
        }
    }
    // Bounded CLI checks must fail promptly when their fixture is missing.
    while (!roms_loaded && !frame_limit) {
        const auto reply = Frontend::pick_rom_zip();
        if (reply.cancelled) { SDL_Quit(); return 0; }
        if (!reply.error.empty()) {
            std::cerr << "ROM file picker: " << reply.error << '\n';
            SDL_Quit(); return 1;
        }
        RomLoader::set_source(reply.path);
        if (!(roms_loaded = roms.load_aburner2())) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Unable to load ROM set",
                "Choose a complete After Burner II (aburner2) ROM ZIP. "
                "Every required file must match the expected size and CRC. See roms/README.md.", nullptr);
            continue;
        }
        if (!saved_rom_path.empty()) {
            std::ofstream saved(saved_rom_path);
            if (!(saved << reply.path << '\n'))
                std::cerr << "Cannot save ROM ZIP location to " << saved_rom_path << '\n';
        }
    }
    if (!roms_loaded) {
        std::cerr << "Failed to load ROM set (see roms/README.md).\n";
        SDL_Quit(); return 1;
    }
    std::cout << "ROM set loaded OK." << std::endl;
    if (start_stage && start_stage > NativeStageSkip::stage_count(roms))
        throw std::runtime_error("Stage number out of range (1.." + std::to_string(NativeStageSkip::stage_count(roms)) + ")");
    if (practice_start_stage) StageCatalog::get(roms, practice_start_stage);

    GameSession game(roms);game.capture_music(true);
    std::unique_ptr<Frontend::NativeMusic> music_player;
    auto take_audio=[&]{auto samples=game.take_audio();auto chunks=game.take_music();return music_player?music_player->mix(std::move(samples),std::move(chunks),game.flight_audio()):samples;};
    unsigned recording_session=0;
    std::unique_ptr<PhysicalRecording> recording;
    auto advance = [&](const GameControls& input) {
        if (recording && !game.paused()) recording->append(game.info().number,input);
        return game.advance(input);
    };
    auto startup = [&] {
        // Original cold boot with the same physical coin/start pulses as the
        // verified bridge. Never seed gameplay state or skip board frames.
        for(unsigned f=0;f<600;++f) {
            if ((f & 15) == 0) SDL_PumpEvents();
            GameControls input;
            input.coin=f>=360&&f<372; input.start=f>=420&&f<432;
            advance(input);
            take_audio();game.take_feedback();
        }
        if (game.custom_stage_active()) {
            SDL_PumpEvents();
            game.enter_custom_stage([&] { SDL_PumpEvents(); take_audio(); game.take_feedback(); });
            if (music_player) music_player->mix({}, game.take_music());
            SDL_PumpEvents();
            std::cout << "Custom stage ready: " << game.custom_stage_definition()->name
                      << " (slot " << game.custom_stage_definition()->slot
                      << ", donor " << game.custom_stage_definition()->donor_stage() << ")" << std::endl;
        } else if (start_stage) {
            SDL_PumpEvents();
            game.debug_skip_to_stage(start_stage);if(music_player)music_player->mix({},game.take_music());
            SDL_PumpEvents();
            std::cout << "Debug stage skip: entered stage " << start_stage << std::endl;
        }
    };

    const size_t frame_pixels = SCREEN_WIDTH * SCREEN_HEIGHT;
    std::vector<uint32_t> texture_pixels(frame_pixels);

    auto settings=Frontend::load_settings(settings_path,Frontend::pixel_art_available());
    const auto stored_shader_preset=settings.shader_preset,stored_shader_runtime=settings.shader_runtime;
    if(!hud_atlas.empty()){settings.hud_atlas=hud_atlas;settings.hud=Frontend::Hud::custom;}
    if(!shader_runtime.empty())settings.shader_runtime=shader_runtime;
    if(!shader_preset.empty()){settings.shader_preset=shader_preset;settings.crt=Frontend::Crt::retroarch;}

    constexpr int SCALE = 3;
    SDL_Window* window = SDL_CreateWindow(
        "AfterBurner2-Recomp",
        Frontend::viewport_width(settings) * SCALE, SCREEN_HEIGHT * SCALE,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window)
    {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }
    const auto requested_rate=[&](const Frontend::Settings& value){
        return rate_override>=0?unsigned(rate_override):value.display_hz;
    };
    const auto size_window=[&](const Frontend::Settings& value){
        if(value.fullscreen)return;
        const float density=SDL_GetWindowPixelDensity(window);
        if(density<=0)return;
        const unsigned h=value.window_height;
        const float height=h?h/density:float(SCREEN_HEIGHT*SCALE);
        const float ratio=value.viewport==Frontend::Viewport::wide16_10?1.6f:
            value.viewport==Frontend::Viewport::wide16_9?16.f/9:Frontend::viewport_width(value)/224.f;
        if(!SDL_SetWindowSize(window,int(std::lround(height*ratio)),int(std::lround(height))))
            std::cerr<<"Window size unavailable: "<<SDL_GetError()<<'\n';
    };
    if(settings.window_height)size_window(settings);
    if(legacy_1440 && !settings.fullscreen) {
        const float density=SDL_GetWindowPixelDensity(window);
        if(density<=0 || !SDL_SetWindowSize(window,int(std::lround(2560/density)),int(std::lround(1440/density))) ||
            !SDL_SyncWindow(window))std::cerr<<"1440p window size unavailable: "<<SDL_GetError()<<'\n';
    }

    SDL_GPUDevice* gpu_device=nullptr;
    SDL_Renderer* renderer=nullptr;
    bool native_shader_backend=false;
    int native_vsync=1;
    const auto create_renderer=[&](bool native_shader,const Frontend::Settings& config) {
        native_shader_backend=false;
#ifdef __APPLE__
        if(native_shader) {
            renderer=SDL_CreateRenderer(window,"metal");
            native_shader_backend=renderer!=nullptr;
        } else
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
        if(native_shader) {
            renderer=SDL_CreateRenderer(window,"vulkan");
            native_shader_backend=renderer!=nullptr;
        } else
#else
        (void)native_shader;
#endif
        {
            gpu_device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL|SDL_GPU_SHADERFORMAT_SPIRV,false,nullptr);
            renderer=gpu_device?SDL_CreateGPURenderer(gpu_device,window):nullptr;
            if(renderer)SDL_SetGPUAllowedFramesInFlight(gpu_device,PRESENTATION_FRAMES_IN_FLIGHT);
            else {
                if(gpu_device)SDL_DestroyGPUDevice(gpu_device);gpu_device=nullptr;
                renderer=SDL_CreateRenderer(window,nullptr);
            }
        }
        if(!renderer)return false;
#ifdef _WIN32
        const bool win_vulkan=(gpu_device && SDL_GetGPUDeviceDriver(gpu_device) &&
            std::string_view(SDL_GetGPUDeviceDriver(gpu_device))=="vulkan") ||
            std::string_view(SDL_GetRendererName(renderer))=="vulkan";
        native_vsync=win_vulkan?0:1;
#else
        native_vsync=1;
#endif
        if(!SDL_SetRenderVSync(renderer,requested_rate(config)?0:native_vsync) && requested_rate(config))
            std::cerr<<"Presentation could not disable renderer VSync: "<<SDL_GetError()<<'\n';
        return true;
    };
    std::string shader_status;
    std::unique_ptr<Frontend::NativeSlang> slang_renderer;
    const bool requested_shader=settings.crt==Frontend::Crt::retroarch;
    const bool requested_shader_backend=requested_shader && !settings.shader_preset.empty();
    if(!create_renderer(requested_shader_backend,settings)) {
        if(!requested_shader_backend)throw std::runtime_error(std::string("SDL renderer unavailable: ")+SDL_GetError());
        shader_status="Shader display backend unavailable: "+std::string(SDL_GetError());
        std::cerr<<shader_status<<"; trying the normal game display.\n";
        settings.crt=Frontend::Crt::off;
        if(!shader_preset.empty())settings.shader_preset=stored_shader_preset;
        if(!shader_runtime.empty())settings.shader_runtime=stored_shader_runtime;
        if(!create_renderer(false,settings))throw std::runtime_error(std::string("SDL renderer unavailable: ")+SDL_GetError());
    }
    if(settings.crt==Frontend::Crt::retroarch) {
        slang_renderer=std::make_unique<Frontend::NativeSlang>(renderer,window);
        if(settings.shader_preset.empty() || !slang_renderer->load(settings.shader_preset,settings.shader_runtime)) {
            shader_status=settings.shader_preset.empty()?"CHOOSE A .SLANGP PRESET":slang_renderer->error();
            std::cerr<<"RetroArch shader unavailable: "<<shader_status<<"; using Off.\n";
            settings.crt=Frontend::Crt::off;slang_renderer.reset();
            if(!shader_preset.empty())settings.shader_preset=stored_shader_preset;
            if(!shader_runtime.empty())settings.shader_runtime=stored_shader_runtime;
            if(native_shader_backend) {
                SDL_DestroyRenderer(renderer);renderer=nullptr;
                if(!create_renderer(false,settings))throw std::runtime_error(SDL_GetError());
            }
        } else shader_status="ACTIVE: "+std::filesystem::path(settings.shader_preset).filename().string();
    }

    if (!SDL_SetRenderLogicalPresentation(renderer, SCREEN_WIDTH, SCREEN_HEIGHT,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX))
        throw std::runtime_error(std::string("SDL logical presentation failed: ") + SDL_GetError());

    SDL_Texture* texture = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, SCREEN_WIDTH, SCREEN_HEIGHT);
    if (!texture)
    {
        std::cerr << "SDL_CreateTexture failed: " << SDL_GetError() << std::endl;
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    // SDL3 defaults to linear filtering; retain the arcade pixel presentation.
    if (!SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST))
        throw std::runtime_error(std::string("SDL texture scaling failed: ") + SDL_GetError());

#ifdef SDL_PLATFORM_ANDROID
    const auto private_content_root=std::filesystem::path(settings_path).parent_path();
    auto content_imports=std::make_unique<Frontend::AndroidContentImports>(private_content_root);
    music_player=std::make_unique<Frontend::NativeMusic>(settings_path+".audio",private_content_root/"soundtrack");
#else
    music_player=std::make_unique<Frontend::NativeMusic>(settings_path.empty()?"":settings_path+".audio");
#endif
    Frontend::load_controller_database();
    auto input_manager=std::make_unique<Frontend::NativeInput>(settings_path.empty()?"":settings_path+".inputs");
    Frontend::NativeTouch touch;
#ifdef SDL_PLATFORM_ANDROID
    touch.enabled=!SDL_IsTV();
#endif
    auto touch_aspect=[&]{int w=1,h=1;SDL_GetWindowSize(window,&w,&h);return float(w)/std::max(1,h);};
    std::optional<SDL_FingerID> menu_finger;
    float menu_touch_y{},menu_scroll_y{};
    bool menu_touch_moved{};
    SDL_InitSubSystem(SDL_INIT_HAPTIC); // Optional joystick haptic fallback.
    auto feedback=std::make_unique<Frontend::NativeHaptics>(*input_manager,settings_path.empty()?"":settings_path+".haptics");
    game.capture_feedback(feedback->settings.enabled);
    game.set_dip_switches(Frontend::dip_switches(settings));
    if (!recording_path.empty()) recording=std::make_unique<PhysicalRecording>(recording_path,roms,game.dip_switches());
    if (!Frontend::apply_settings(window,renderer,texture,settings)) {
        std::cerr << "Saved presentation settings unavailable: " << SDL_GetError() << '\n';
        const auto lives=settings.lives,difficulty=settings.difficulty;
        settings={};settings.lives=lives;settings.difficulty=difficulty;
        if(!Frontend::apply_settings(window,renderer,texture,settings)) throw std::runtime_error(SDL_GetError());
    }
    Frontend::SpriteScaler sprite_scaler;
    auto hud_renderer=std::make_unique<Frontend::NativeHud>(renderer,roms);
    auto crt_renderer=std::make_unique<Frontend::NativeCrt>(renderer);
    using AircraftRenderer=std::unique_ptr<Frontend::NativePlayerAircraft>;
    AircraftRenderer aircraft_renderer,enemy_renderer;
    const Presentation::EnemyAircraftAssets enemy_catalog(
        std::span(roms.maincpu.rom,roms.maincpu.length),std::span(roms.subcpu.rom,roms.subcpu.length));
    auto menu=std::make_unique<Frontend::NativeMenu>(renderer,roms,settings,Frontend::pixel_art_available());
    auto& mapping=menu->sprite_mapping;
    try {
        mapping=Frontend::SpritePack::read(settings.sprite_pack);
        if(!settings.sprite_pack.empty()){
            auto available=settings;
            mapping.select(available,settings.sprite_pack);
            settings.enemy_sprite_pack=0;
            settings.enemy_mask&=available.enemy_mask;
            for(const auto& group:Frontend::sprite_categories)
                if(!(available.*group.enabled))settings.*group.enabled=false;
        }
    } catch(const std::exception& error){
        std::cerr<<"Saved sprite pack unavailable: "<<error.what()<<'\n';
        Frontend::SpritePack{}.select(settings,"");
        settings.profile=Frontend::GraphicsProfile::custom;
        try {mapping=Frontend::SpritePack::read("");} catch(const std::exception&){}
    }
    const auto build_player=[&](const Frontend::Settings& value,AircraftRenderer& result){
        try {
            auto next=std::make_unique<Frontend::NativePlayerAircraft>(renderer);
            if(!player_aircraft.empty() || value.hd_player_sprite){
                const auto path=player_aircraft.empty()?Frontend::bundled_aircraft(mapping.first("player"),settings_path):
                    std::filesystem::path(player_aircraft);
                if(!next->load(path))throw std::runtime_error(next->load_error());
                std::cout<<"Player-aircraft HD pack: "<<next->supported_roots().size()<<" registered poses.\n";
            }
            result=std::move(next);
            return true;
        } catch(const std::exception& error) {
            std::cerr<<"Player-aircraft pack unavailable: "<<error.what()<<'\n';
            return false;
        }
    };
    const auto build_enemies=[&](const Frontend::Settings& value,AircraftRenderer& result,Frontend::NativeHud& hud){
        try {
            std::vector<std::filesystem::path> paths,damage_paths;
            mapping.scene_paths(value,settings_path,enemy_aircraft,paths,damage_paths);
            if(value.hd_arcade_overlays){
                if(hud.arcade_overlay_tiles().none() && !hud.load_arcade_overlays(mapping.first("text-atlas")))
                    throw std::runtime_error(hud.custom_error());
                if(hud.arcade_scoreboard_tiles().none() && !hud.load_arcade_scoreboard(mapping.first("scoreboard-atlas")))
                    throw std::runtime_error(hud.custom_error());
            }
            if(paths.empty() && damage_paths.empty()){result.reset();return true;}
            auto next=std::make_unique<Frontend::NativePlayerAircraft>(renderer);
            // All scene packs share hardware sprite order and ownership.
            // Reuse only the accepted bundled scene on an Advanced edit.
            // Explicit pack selection, external files and backend changes reload.
            const auto* reuse=!menu->selecting_sprites && enemy_aircraft.empty() &&
                (value.sprite_pack.empty() || value.sprite_pack=="hd") ? enemy_renderer.get() : nullptr;
            if(!next->load_packs(paths,&enemy_catalog,damage_paths,reuse))throw std::runtime_error(next->load_error());
            std::cout<<(value.hd_ground_sprites || value.hd_missile_sprites || value.hd_explosion_sprites || value.hd_afterburner_sprites ||
                         value.hd_vulcan_sprites || value.hd_targeting_sprites || value.hd_tanker_sprites || value.hd_carrier_sprites ||
                         value.hd_ground_service_sprites || value.hd_scenery_sprites || value.hd_player_damage_sprites ||
                         value.hd_arcade_overlays || value.hd_gameplay_hud?
                         "Enemy HD packs: ":"Enemy-aircraft HD pack: ")
                     <<next->supported_roots().size()<<" registered poses.\n";
            result=std::move(next);
            return true;
        } catch(const std::exception& error) {
            std::cerr<<"Enemy sprite pack unavailable: "<<error.what()<<'\n';
            return false;
        }
    };
    const auto load_gameplay_hud=[&](const Frontend::Settings& value,Frontend::NativeHud& hud) {
        if(!value.hd_gameplay_hud || hud.gameplay_hud_tiles().any())return true;
        try {
            if(!hud.load_gameplay_hud(mapping.first("hud-atlas")))throw std::runtime_error(hud.custom_error());
            return true;
        } catch(const std::exception& error) {
            std::cerr<<"Gameplay HUD atlas unavailable: "<<error.what()<<'\n';
            return false;
        }
    };
    if(!load_gameplay_hud(settings,*hud_renderer))settings.hd_gameplay_hud=false;
    if(!build_player(settings,aircraft_renderer)){
        aircraft_renderer=std::make_unique<Frontend::NativePlayerAircraft>(renderer);
        settings.hd_player_sprite=false;
    }
    if(!build_enemies(settings,enemy_renderer,*hud_renderer)){
        // Retry the air pack and each requested independent pack in order.
        const auto requested=settings;
        constexpr bool Frontend::Settings::* independent[]{
            &Frontend::Settings::hd_ground_sprites,&Frontend::Settings::hd_missile_sprites,
            &Frontend::Settings::hd_explosion_sprites,&Frontend::Settings::hd_tanker_sprites,
            &Frontend::Settings::hd_carrier_sprites,&Frontend::Settings::hd_ground_service_sprites,
            &Frontend::Settings::hd_scenery_sprites,&Frontend::Settings::hd_afterburner_sprites,
            &Frontend::Settings::hd_vulcan_sprites,&Frontend::Settings::hd_targeting_sprites,
            &Frontend::Settings::hd_player_damage_sprites,&Frontend::Settings::hd_arcade_overlays,
            &Frontend::Settings::hd_gameplay_hud};
        for(auto choice:independent)settings.*choice=false;
        if(!build_enemies(settings,enemy_renderer,*hud_renderer)){
            settings.enemy_sprite_pack=0;settings.enemy_mask=0;enemy_aircraft.clear();
            for(unsigned i=1;i<Frontend::enemy_sprite_pack_count;++i)if(requested.enemy_mask&(1u<<i)){
                settings.enemy_mask|=1u<<i;
                if(!build_enemies(settings,enemy_renderer,*hud_renderer))settings.enemy_mask&=~(1u<<i);
            }
        }
        for(auto choice:independent)if(requested.*choice){
            settings.*choice=true;
            if(!build_enemies(settings,enemy_renderer,*hud_renderer))settings.*choice=false;
        }
    }
    const auto atlas_path=settings.hud_atlas.empty()?settings_path+".hud.png":settings.hud_atlas;
    if(!hud_renderer->load_custom(atlas_path) && settings.hud==Frontend::Hud::custom) {
        std::cerr<<"Custom HUD atlas unavailable: "<<atlas_path<<" ("<<hud_renderer->custom_error()<<"); using Sharp 3x.\n";
        settings.hud=Frontend::Hud::sharp;
    }
    std::vector<uint32_t> effect_pixels,effect_background;
    std::unique_ptr<Frontend::GPUSpriteScaler> gpu_scaler;
#ifdef __APPLE__
    std::unique_ptr<Frontend::NativeMetalSpriteScaler> metal_scaler;
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
    std::unique_ptr<Frontend::NativeVulkanSpriteScaler> vulkan_scaler;
#endif
    const auto accelerated_sprites=[&] {
#ifdef __APPLE__
        if(metal_scaler)return true;
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
        if(vulkan_scaler)return true;
#endif
        return bool(gpu_scaler);
    };
    const auto create_sprite_scaler=[&] {
        if(gpu_device)gpu_scaler=std::make_unique<Frontend::GPUSpriteScaler>(renderer);
#ifdef __APPLE__
        else if(native_shader_backend)metal_scaler=std::make_unique<Frontend::NativeMetalSpriteScaler>(renderer);
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
        else if(native_shader_backend) {
            try {vulkan_scaler=std::make_unique<Frontend::NativeVulkanSpriteScaler>(renderer);}
            catch(const std::exception& error) {std::cerr<<"Native Vulkan sprite filters unavailable: "<<error.what()<<"; using CPU composition.\n";}
        }
#endif
        if(profile) {
            int vsync=0;SDL_GetRenderVSync(renderer,&vsync);
            std::cout<<"Native renderer: "<<SDL_GetRendererName(renderer)
                <<" backend="<<(gpu_device?SDL_GetGPUDeviceDriver(gpu_device):SDL_GetRendererName(renderer))
                <<" continuation="<<XBoardCpuContinuation::backend_name()
                <<" filters="<<(gpu_device?"gpu":
#ifdef __APPLE__
                    metal_scaler?"metal-gpu":
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
                    vulkan_scaler?"vulkan-gpu":
#endif
                    "cpu")<<" SDL="<<SDL_GetVersion()<<" vsync="<<vsync<<'\n';
        }
    };
    const auto release_sprite_scalers=[&] {
        gpu_scaler.reset();
#ifdef __APPLE__
        metal_scaler.reset();
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
        vulkan_scaler.reset();
#endif
    };
    create_sprite_scaler();
    std::unique_ptr<Presentation::EnvironmentArt> environment_art;
    bool environment_art_checked=false;
    std::unique_ptr<Presentation::ShadowArt> shadow_art;
    bool shadow_art_checked=false;
    std::unique_ptr<Presentation::WideScene> wide_renderer;
    Presentation::FlightInterpolation flight_interpolation;
    Frontend::FlightEffects flight_effects;
    Frontend::SpriteMotion sprite_motion;
    Frontend::OriginalAircraftLayer original_aircraft;
    Frontend::OriginalAircraftLayer aircraft_exhaust_layer,aircraft_effects_layer;
    const auto motion_capture=[&](const Frontend::Settings& value){
        return requested_rate(value) && value.crt!=Frontend::Crt::retroarch;
    };
    double primary_scene_ms=0;
    SDL_Texture* sprite_texture=nullptr;
    unsigned sprite_texture_factor=0;
    uint64_t last_sprite_frame=UINT64_MAX;
    auto last_sprite_filter=Frontend::SpriteFilter::none;
    std::shared_ptr<CustomStage::StagePackage> active_stage_package;
    const auto configure_scene_art=[&](const CustomStage::StagePackage* package){
        if(!wide_renderer)return;
        const auto installed=enemy_renderer ? enemy_renderer->stage_art(package) : std::vector<unsigned>{};
        Frontend::configure_stage_art(*wide_renderer,
            enemy_renderer?enemy_renderer->supported_art():std::span<const Presentation::SpriteArtSelection>{},
            game.custom_stage_definition(),installed);
    };
    const auto configure_sprite_texture=[&](const Frontend::Settings& value) {
        if(value.detailed_horizon && !environment_art_checked){
            environment_art=Frontend::load_environment_art(mapping.first("horizon"));
            environment_art_checked=true;
            if(!environment_art)std::cerr<<"HD environment art unavailable; using detailed horizon shading.\n";
        }
        if(value.detailed_shadows && !shadow_art_checked){
            shadow_art=Frontend::load_shadow_art(game.current_rom(),mapping.first("shadows"));
            shadow_art_checked=true;
            if(!shadow_art)std::cerr<<"HD shadow masks unavailable; using built-in cast shadows.\n";
        }
        const bool detached=Frontend::is_wide(value)||value.hud!=Frontend::Hud::original||aircraft_renderer->available()||
            enemy_renderer||motion_capture(value)||value.detailed_horizon||value.detailed_shadows||value.hd_gameplay_hud;
        flight_effects.reset();flight_interpolation.reset();sprite_motion.reset();original_aircraft.reset();aircraft_exhaust_layer.reset();aircraft_effects_layer.reset();
        if(detached && (!wide_renderer || wide_renderer->view().width!=Frontend::viewport_width(value)))
            wide_renderer=std::make_unique<Presentation::WideScene>(game.current_rom(),Frontend::viewport_width(value));
        if(!detached)wide_renderer.reset();
        if(detached&&integrated_scene){
            // Keep a settings copy for the whole partial frame, including
            // hidden Practice/Shuffle startup and renderer replacement.
            game.capture_wide_scene(true,Frontend::viewport_width(value),
                [&,options=value](const auto& clip,uint64_t frame,const auto& layers){
                    const auto started=SDL_GetPerformanceCounter();
                    wide_renderer->render_primary_clip(clip,frame,layers,options.ground,Frontend::is_wide(options),
                        options.hud==Frontend::Hud::original,environment_art && options.detailed_horizon && game.custom_stage_sky().active);
                    primary_scene_ms+=(SDL_GetPerformanceCounter()-started)*1000.0/SDL_GetPerformanceFrequency();
                },false,[&](uint64_t frame){
                    const auto started=SDL_GetPerformanceCounter();wide_renderer->finish_primary_frame(frame);
                    primary_scene_ms+=(SDL_GetPerformanceCounter()-started)*1000.0/SDL_GetPerformanceFrequency();
                });
        }else game.capture_wide_scene(detached,Frontend::viewport_width(value));
        if(wide_renderer){
            const unsigned translucent=(value.clouds?(1u<<unsigned(Presentation::Effect::cloud)):0)|
                (value.trails?(1u<<unsigned(Presentation::Effect::missile_trail)):0)|
                (value.explosions?(1u<<unsigned(Presentation::Effect::explosion)):0)|
                (value.afterburner?(1u<<unsigned(Presentation::Effect::afterburner)):0);
            wide_renderer->player_aircraft(aircraft_renderer->available(),translucent,aircraft_renderer->supported_roots());
            wide_renderer->aircraft_exhaust([&](const auto& draw){return aircraft_renderer->exhaust(draw);});
            configure_scene_art(active_stage_package.get());
            wide_renderer->arcade_text_overlays(value.hd_arcade_overlays?hud_renderer->arcade_overlay_tiles():std::bitset<512>{});
            wide_renderer->arcade_scoreboard(value.hd_arcade_overlays?hud_renderer->arcade_scoreboard_tiles():std::bitset<512>{});
            wide_renderer->gameplay_hud(value.hd_gameplay_hud?hud_renderer->gameplay_hud_tiles():std::bitset<512>{});
            wide_renderer->flight_motion(motion_capture(value) || value.flight_effects);
            wide_renderer->environment_detail(value.detailed_horizon,value.detailed_shadows,environment_art.get(),value.skies);
            wide_renderer->cast_shadow_art(shadow_art.get());
        }

        if(accelerated_sprites()) {last_sprite_frame=UINT64_MAX;return true;}
        if(value.sprites==Frontend::SpriteFilter::none && !value.clouds && !value.trails && !value.explosions && !value.afterburner && !value.ground && !detached) return true;
        const auto factor=Frontend::sprite_factor(value.sprites);
        auto* next=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,Frontend::viewport_width(value)*factor,SCREEN_HEIGHT*factor);
        if(!next || !Frontend::apply_settings(window,renderer,next,value)) {SDL_DestroyTexture(next);return false;}
        SDL_DestroyTexture(sprite_texture);sprite_texture=next;sprite_texture_factor=factor;last_sprite_frame=UINT64_MAX;
        return true;
    };
    if(!configure_sprite_texture(settings)) {
        std::cerr<<"Saved sprite filter unavailable: "<<SDL_GetError()<<'\n';
        settings.sprites=Frontend::SpriteFilter::none;
    }
    const bool native_planes=!wide_renderer;
    game.capture_ground_horizon(settings.ground&&native_planes);
    game.capture_sprite_scene(native_planes && (settings.clouds || settings.trails || settings.explosions || settings.afterburner));
    game.capture_sprite_presentation(native_planes && (accelerated_sprites() || settings.sprites!=Frontend::SpriteFilter::none || settings.clouds || settings.trails || settings.explosions || settings.afterburner || settings.ground));
    menu->settings=settings;
    auto custom_stage_renderer=std::make_unique<Frontend::NativeCustomStage>(renderer);
    std::shared_ptr<const Frontend::DecodedMusic> active_stage_music;
    // Scene presentation reads sprite pixels directly, and a custom stage's ROM
    // view can differ from the canonical set. Rebuild it against the new view.
    game.rom_changed=[&](const Roms& active){
        flight_effects.reset();flight_interpolation.reset();sprite_motion.reset();original_aircraft.reset();aircraft_exhaust_layer.reset();aircraft_effects_layer.reset();
        if(!wide_renderer)return;
        const auto& value=menu->settings;
        wide_renderer=std::make_unique<Presentation::WideScene>(active,Frontend::viewport_width(value));
        const unsigned translucent=(value.clouds?(1u<<unsigned(Presentation::Effect::cloud)):0)|
            (value.trails?(1u<<unsigned(Presentation::Effect::missile_trail)):0)|
            (value.explosions?(1u<<unsigned(Presentation::Effect::explosion)):0)|
            (value.afterburner?(1u<<unsigned(Presentation::Effect::afterburner)):0);
        wide_renderer->player_aircraft(aircraft_renderer->available(),translucent,aircraft_renderer->supported_roots());
        wide_renderer->aircraft_exhaust([&](const auto& draw){return aircraft_renderer->exhaust(draw);});
        configure_scene_art(nullptr);
        wide_renderer->arcade_text_overlays(value.hd_arcade_overlays?hud_renderer->arcade_overlay_tiles():std::bitset<512>{});
        wide_renderer->arcade_scoreboard(value.hd_arcade_overlays?hud_renderer->arcade_scoreboard_tiles():std::bitset<512>{});
        wide_renderer->gameplay_hud(value.hd_gameplay_hud?hud_renderer->gameplay_hud_tiles():std::bitset<512>{});
        wide_renderer->flight_motion(motion_capture(value) || value.flight_effects);
        wide_renderer->environment_detail(value.detailed_horizon,value.detailed_shadows,environment_art.get(),value.skies);
        wide_renderer->cast_shadow_art(shadow_art.get());
    };
    Frontend::NativePractice practice;
    using PlusMode=Frontend::Plus::Mode;
    auto replay_folder=std::filesystem::path(settings_path).parent_path()/"replays";
    menu->refresh_replays=[&]{
        namespace fs=std::filesystem;
        menu->replays.clear();
        std::error_code ec;
        const auto& folder=replay_folder;
        const auto identity=PhysicalRecording::identity(roms);
        fs::create_directories(folder,ec);
        for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
            const auto& path=it->path();
            if(path.extension()==".json" || !it->is_regular_file(ec))continue;
            Frontend::Plus::Replay item;
            item.path=path;
            item.read(identity,false);
            menu->replays.push_back(std::move(item));
        }
        if(ec)menu->notice="CANNOT READ REPLAYS FOLDER";
        std::sort(menu->replays.begin(),menu->replays.end(),[](const auto& a,const auto& b){return a.path<b.path;});
    };
    menu->practice_allowed=recording_path.empty();
    menu->shuffle_allowed=recording_path.empty();
    menu->custom_stage_allowed=recording_path.empty();
    menu->records.load(settings_path);
    menu->custom_hud_available=hud_renderer->custom_available();
    menu->player_sprite_override=!player_aircraft.empty();
    menu->enemy_sprite_override=!enemy_aircraft.empty();
    menu->feedback=feedback.get();menu->input=input_manager.get();menu->music=music_player.get();
    menu->shader_status=shader_status;
    auto accepted_settings=settings;
    std::optional<Frontend::Settings> pending_shader_settings;
    bool applying_shader_settings=false;
    auto shader_dialog=std::make_shared<FileDialogState>();
    auto sprite_dialog=std::make_shared<FileDialogState>();
#ifndef SDL_PLATFORM_ANDROID
    menu->browse_sprites=[&]{
        {
            std::lock_guard lock(sprite_dialog->mutex);
            if(sprite_dialog->active || sprite_dialog->reply)return;
            sprite_dialog->active=true;
        }
        static const SDL_DialogFileFilter filter{"Sprite pack","spritepack"};
        auto request=std::make_unique<FileDialogRequest>();
        request->state=sprite_dialog;
        SDL_ShowOpenFileDialog(file_dialog_result,request.release(),window,&filter,1,nullptr,false);
    };
#endif
    menu->choose_shader=[&] {
        {
            std::lock_guard lock(shader_dialog->mutex);
            if(shader_dialog->active || shader_dialog->reply)return;
            shader_dialog->active=true;
        }
        static const SDL_DialogFileFilter filter{"RetroArch Slang preset","slangp"};
        auto request=std::make_unique<FileDialogRequest>();
        request->state=shader_dialog;request->initial_path=menu->settings.shader_preset;
#ifdef __APPLE__
        if(request->initial_path.empty())if(const char* user_home=std::getenv("HOME")) {
            const auto installed=std::filesystem::path(user_home)/"Library/Application Support/RetroArch/shaders/shaders_slang/crt";
            std::error_code error;
            if(std::filesystem::is_directory(installed,error))request->initial_path=installed.string();
        }
#endif
        auto* raw=request.release();
        SDL_ShowOpenFileDialog(file_dialog_result,raw,window,&filter,1,
            raw->initial_path.empty()?nullptr:raw->initial_path.c_str(),false);
    };
#ifdef SDL_PLATFORM_ANDROID
    menu->shader_library=Frontend::imported_shader_presets(private_content_root/"shaders");
    menu->import_status="SLANG PLAYBACK UNAVAILABLE ON ANDROID";
    menu->choose_shader=[&]{menu->open_shader_library();};
    menu->import_music=[&]{
        if(content_imports->choose(Frontend::AndroidContentImports::Kind::music,window))
            music_player->notice="CHOOSE FILES - IMPORTING INTO LIBRARY";
    };
    menu->import_shaders=[&]{
        if(content_imports->choose(Frontend::AndroidContentImports::Kind::shaders,window))
            menu->import_status="CHOOSE ZIP - IMPORTING INTO LIBRARY";
    };
    menu->select_imported_shader=[&](const std::string&) {
        menu->import_status="IMPORTED - SLANG PLAYBACK UNAVAILABLE";
    };
#endif
    const auto prepare_fullscreen=[&](const Frontend::Settings& value) {
#ifdef _WIN32
        if(!value.fullscreen)return;
        // Cold fullscreen submissions can block for hundreds of milliseconds.
        // Prepare the allowed in-flight queue before playback/pacing starts,
        // or while transition callers have playback paused. Never advance the
        // board or consume/generate PCM to repay renderer initialization time.
        const bool had_viewport=SDL_RenderViewportSet(renderer);
        SDL_Rect viewport{};SDL_GetRenderViewport(renderer,&viewport);
        std::fill(texture_pixels.begin(),texture_pixels.end(),0xff000000u);
        if(!SDL_UpdateTexture(texture,nullptr,texture_pixels.data(),SCREEN_WIDTH*4))
            throw std::runtime_error(SDL_GetError());
        SDL_SetRenderViewport(renderer,nullptr);
        for(unsigned i=0;i<PRESENTATION_FRAMES_IN_FLIGHT;++i) {
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            if(!SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer,texture,nullptr,nullptr) ||
                !SDL_RenderPresent(renderer))throw std::runtime_error(SDL_GetError());
        }
        SDL_SetRenderViewport(renderer,had_viewport?&viewport:nullptr);
#else
        (void)value;
#endif
    };
    // Renderer-owned objects release their textures before the backend dies.
    // Board, audio, input, menus and the current frame remain live throughout.
    const auto rebuild_renderer=[&](bool native_shader,const Frontend::Settings& value) {
        slang_renderer.reset();menu->rebind(nullptr,roms);hud_renderer->rebind(nullptr);
        original_aircraft.release();aircraft_exhaust_layer.release();aircraft_effects_layer.release();
        aircraft_renderer.reset();enemy_renderer.reset();crt_renderer.reset();custom_stage_renderer.reset();
        if(!accelerated_sprites())SDL_DestroyTexture(sprite_texture);
        release_sprite_scalers();sprite_texture=nullptr;sprite_texture_factor=0;
        SDL_DestroyTexture(texture);texture=nullptr;
        SDL_DestroyRenderer(renderer);renderer=nullptr;
        if(gpu_device)SDL_DestroyGPUDevice(gpu_device);gpu_device=nullptr;
        if(!create_renderer(native_shader,value))throw std::runtime_error(std::string("Display backend unavailable: ")+SDL_GetError());
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,SCREEN_WIDTH,SCREEN_HEIGHT);
        if(!texture || !Frontend::apply_settings(window,renderer,texture,value))throw std::runtime_error(SDL_GetError());
        hud_renderer->rebind(renderer);crt_renderer=std::make_unique<Frontend::NativeCrt>(renderer);
        custom_stage_renderer=std::make_unique<Frontend::NativeCustomStage>(renderer);
        custom_stage_renderer->set_package(active_stage_package);
        if(!build_player(value,aircraft_renderer))
            aircraft_renderer=std::make_unique<Frontend::NativePlayerAircraft>(renderer);
        build_enemies(value,enemy_renderer,*hud_renderer);
        create_sprite_scaler();
        menu->rebind(renderer,roms);
        if(!configure_sprite_texture(value))throw std::runtime_error(SDL_GetError());
        last_sprite_frame=UINT64_MAX;
        prepare_fullscreen(value);
    };
    menu->apply=[&](const Frontend::Settings& changed) {
        const auto previous=accepted_settings;
        const bool shader_change=changed.crt!=previous.crt &&
            (changed.crt==Frontend::Crt::retroarch || previous.crt==Frontend::Crt::retroarch);
        if(menu->selecting_sprites && pending_shader_settings){menu->setting_error="FINISH SHADER CHANGE FIRST";return false;}
        if(!applying_shader_settings && (pending_shader_settings || shader_change ||
                changed.shader_preset!=previous.shader_preset || changed.shader_runtime!=previous.shader_runtime)) {
            if(changed.crt==Frontend::Crt::retroarch && changed.shader_preset.empty()) {
                menu->shader_status="CHOOSE A .SLANGP PRESET";menu->choose_shader();return false;
            }
            pending_shader_settings=changed;return true;
        }
        if(changed.hud==Frontend::Hud::custom && !hud_renderer->custom_available())return false;
        const bool switching=menu->selecting_sprites;
        const bool new_player=(switching || changed.hd_player_sprite!=previous.hd_player_sprite) && player_aircraft.empty();
        bool new_enemy=switching || (enemy_aircraft.empty() && (changed.enemy_mask!=previous.enemy_mask ||
            changed.enemy_sprite_pack!=previous.enemy_sprite_pack));
        for(const auto& group:Frontend::sprite_categories){
            const auto member=group.enabled;
            if(member!=&Frontend::Settings::hd_player_sprite && member!=&Frontend::Settings::detailed_horizon &&
                member!=&Frontend::Settings::detailed_shadows && changed.*member!=previous.*member)new_enemy=true;
        }
        AircraftRenderer next_player,next_enemy;
        // Stage atlases and CPU artwork too. A rejected mapping must leave
        // the accepted textures and the scene's borrowed pointers intact.
        std::unique_ptr<Frontend::NativeHud> next_hud;
        std::unique_ptr<Presentation::EnvironmentArt> next_environment;
        std::unique_ptr<Presentation::ShadowArt> next_shadows;
        if(switching){
            next_hud=std::make_unique<Frontend::NativeHud>(renderer,roms);
            if(!next_hud->load_custom(atlas_path) && changed.hud==Frontend::Hud::custom)return false;
            if(changed.detailed_horizon)next_environment=Frontend::load_environment_art(mapping.first("horizon"));
            if(changed.detailed_shadows)next_shadows=Frontend::load_shadow_art(game.current_rom(),mapping.first("shadows"));
            if((changed.detailed_horizon && !next_environment) || (changed.detailed_shadows && !next_shadows)){
                menu->setting_error="INVALID HORIZON OR SHADOW ART";return false;
            }
        }
        auto& hud=switching?*next_hud:*hud_renderer;
        if((new_player && !build_player(changed,next_player)) ||
           (new_enemy && !build_enemies(changed,next_enemy,hud)) || !load_gameplay_hud(changed,hud)){
            menu->setting_error="SPRITE PACK UNAVAILABLE";
            return false;
        }
        if(!Frontend::apply_settings(window,renderer,texture,changed)) {
            std::cerr << "Presentation setting unavailable: " << SDL_GetError() << '\n';
            Frontend::apply_settings(window,renderer,texture,previous); return false;
        }
        const auto swap_art=[&]{
            if(new_player)aircraft_renderer.swap(next_player);
            if(new_enemy)enemy_renderer.swap(next_enemy);
            if(switching){
                hud_renderer.swap(next_hud);
                environment_art.swap(next_environment);
                shadow_art.swap(next_shadows);
                environment_art_checked=bool(environment_art);
                shadow_art_checked=bool(shadow_art);
                menu->custom_hud_available=hud_renderer->custom_available();
            }
        };
        swap_art();
        if(!configure_sprite_texture(changed)) {
            swap_art();
            configure_sprite_texture(previous);Frontend::apply_settings(window,renderer,texture,previous);
            return false;
        }
        const bool native_planes=!wide_renderer;
        game.capture_ground_horizon(changed.ground&&native_planes);
        game.capture_sprite_scene(native_planes && (changed.clouds || changed.trails || changed.explosions || changed.afterburner));
        game.capture_sprite_presentation(native_planes && (accelerated_sprites() || changed.sprites!=Frontend::SpriteFilter::none || changed.clouds || changed.trails || changed.explosions || changed.afterburner || changed.ground));
        if(requested_rate(changed)!=requested_rate(previous))
            SDL_SetRenderVSync(renderer,requested_rate(changed)?0:native_vsync);
        if(!changed.fullscreen && (changed.window_height!=previous.window_height ||
            (changed.window_height && (previous.fullscreen || changed.viewport!=previous.viewport))))size_window(changed);
        else if(changed.viewport!=previous.viewport&&!changed.fullscreen){
            int ww,wh;SDL_GetWindowSize(window,&ww,&wh);
            SDL_SetWindowSize(window,int(std::lround(wh*Frontend::viewport_width(changed)/224.0)),wh);
            // Refresh the resized GPU swapchain before submitting the new menu.
            SDL_SetRenderViewport(renderer,nullptr);SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);SDL_RenderPresent(renderer);
        }
        SDL_Rect safe_area{int((Frontend::viewport_width(changed)-SCREEN_WIDTH)/2),0,SCREEN_WIDTH,SCREEN_HEIGHT};SDL_SetRenderViewport(renderer,&safe_area);
        if(changed.fullscreen&&!previous.fullscreen)prepare_fullscreen(changed);
        menu->notice.clear();
        accepted_settings=changed;
        if(slang_renderer)slang_renderer->invalidate();
        if(!Frontend::save_settings(settings_path,changed)) {
            menu->notice="SETTINGS NOT SAVED";
            std::cerr << "Cannot save frontend settings to " << settings_path << '\n';
        }
        return true;
    };
    SDL_Rect initial_safe_area{int((Frontend::viewport_width(settings)-SCREEN_WIDTH)/2),0,SCREEN_WIDTH,SCREEN_HEIGHT};SDL_SetRenderViewport(renderer,&initial_safe_area);
    if(!menu_preview.empty()) {
        menu->open(game);for(int row=0;row<3;++row)menu->key(SDLK_DOWN);menu->key(SDLK_RETURN);menu->draw();
        SDL_SetRenderViewport(renderer,nullptr);
        SDL_Surface* preview=SDL_RenderReadPixels(renderer,nullptr);
        if(!preview || !SDL_SaveBMP(preview,menu_preview.c_str())) throw std::runtime_error(SDL_GetError());
        SDL_DestroySurface(preview);
#ifdef SDL_PLATFORM_ANDROID
        content_imports.reset();
#endif
        shader_dialog.reset();slang_renderer.reset();custom_stage_renderer.reset();menu.reset();aircraft_renderer.reset();enemy_renderer.reset();crt_renderer.reset();hud_renderer.reset();feedback.reset();input_manager.reset();music_player.reset();if(!accelerated_sprites())SDL_DestroyTexture(sprite_texture);release_sprite_scalers();SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);if(gpu_device)SDL_DestroyGPUDevice(gpu_device);SDL_DestroyWindow(window);SDL_Quit();return 0;
    }
    std::shared_ptr<CustomStage::StagePackage> initial_custom_stage;
    if(!custom_stage_arg.empty()) initial_custom_stage=Frontend::load_stage_package(custom_stage_arg,stage_asset_args);
    if(!frame_limit && !boot_to_flight && !start_stage && !practice_start_stage && !shuffle_start && !initial_custom_stage) menu->open(game);

    prepare_fullscreen(settings);

#ifdef SDL_PLATFORM_MACOS
    // SDL's Metal GPU renderer can queue the entire HD texture upload behind
    // the first present. Drain it before playback starts so the fourth frame
    // doesn't block on the three in-flight submissions while audio runs dry.
    if(gpu_device && (aircraft_renderer->available() || enemy_renderer)) {
        auto* target=SDL_GetRenderTarget(renderer);
        if((target && !SDL_SetRenderTarget(renderer,nullptr)) ||
           !SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer) ||
           !SDL_RenderPresent(renderer) || !SDL_WaitForGPUIdle(gpu_device) ||
           (target && !SDL_SetRenderTarget(renderer,target)))
            throw std::runtime_error(SDL_GetError());
    }
#endif

    auto audio_output=std::make_unique<Frontend::AudioOutput>(settings_path.empty()?"":settings_path+".output");
    const auto update_display_audio=[&]{
#ifdef SDL_PLATFORM_MACOS
        int w{},h{};
        if(SDL_GetRenderOutputSize(renderer,&w,&h))
            audio_output->large_display(int64_t(w)*h>int64_t(2560)*1440);
#endif
    };
    update_display_audio();
    menu->audio=audio_output.get();
    bool cockpit_enabled=audio_output->settings.profile!=Frontend::AudioProfile::original;
    game.capture_cockpit(cockpit_enabled);
    game.explosion_distance(cockpit_enabled&&audio_output->settings.explosion_distance);
    if (!shuffle_start && !practice_start_stage && !initial_custom_stage && (boot_to_flight || start_stage)) startup();
    music_player->output=audio_output.get();

    const double tick_seconds = GameSession::frame_seconds;
    const double counter_frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    uint64_t previous_counter = SDL_GetPerformanceCounter();
    uint64_t profile_start = previous_counter;
    unsigned profile_frames=0, profile_displays=0;
    std::set<unsigned> moving_roots;
    std::set<std::tuple<unsigned,unsigned,bool,bool>> enemy_draws_seen;
    unsigned profile_camera_motion=0,profile_aircraft_motion=0,profile_authored_motion=0,profile_aligned_exhaust=0;
    double profile_core=0, profile_present=0, profile_filter=0, profile_scene=0, profile_crt=0, profile_audio=0;
    unsigned filter_frames=0;
    Frontend::Performance performance;
    Frontend::FrameTimings frame_timings(SDL_getenv("AB2_FRAME_TIMINGS"),requested_rate(settings)?0:frame_limit);
    using Segment=Frontend::FrameTimings::Segment;
    const auto timing_phases=[&] {
        Frontend::FrameTimings::Phases phases{profile_core,profile_scene,profile_filter,profile_crt,profile_present};
        if(wide_renderer)std::copy(wide_renderer->profile_counters().begin(),wide_renderer->profile_counters().end(),phases.begin()+5);
        phases[9]=profile_audio;
        return phases;
    };
    Frontend::FramePacing pacing(tick_seconds);
    Frontend::PresentationPacing presentation_pacing(tick_seconds);
    const auto clock_origin=previous_counter;
    const auto host_seconds=[&](uint64_t counter){return (counter-clock_origin)/counter_frequency;};
    const auto refresh_rate=[&] {
        const unsigned wanted=requested_rate(menu->settings);
        const auto* mode=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        const float limit=mode?mode->refresh_rate:0;
        return Frontend::PresentationPacing::supported_rate(wanted,limit);
    };
    unsigned active_rate=refresh_rate();
    presentation_pacing.set_rate(active_rate);
    if(requested_rate(menu->settings) && !active_rate)SDL_SetRenderVSync(renderer,native_vsync);
    if(active_rate || profile) {
        int width{},height{};
        SDL_GetRenderOutputSize(renderer,&width,&height);
        const auto* mode=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        std::cout<<(active_rate?std::to_string(active_rate)+" Hz":"Arcade")<<" presentation: "<<width<<'x'<<height<<" drawable, display mode "
                 <<(mode?mode->refresh_rate:0)<<" Hz\n";
    }
#ifdef _WIN32
    uint64_t observed_audio_reprimes=audio_output->status().reprimes;
#endif
    const auto pacing_seconds=[&](double elapsed) {
#ifdef _WIN32
        const auto reprimes=audio_output->status().reprimes;
        // Both Windows playback paths reserve 80 ms. A longer host outage
        // also needs rebasing if the suspended audio worker has not reported
        // exhaustion yet. Check work time and pacing waits: either can stall.
        constexpr double playback_reserve_seconds=0.080;
        if(elapsed>playback_reserve_seconds || reprimes!=observed_audio_reprimes) {
            // Repaying the outage as a burst fills the bounded audio queues
            // and leaves lasting latency. Re-anchor host pacing only; retain
            // every board frame and PCM sample.
            observed_audio_reprimes=reprimes;pacing.reset();return tick_seconds;
        }
#endif
        return elapsed;
    };
    bool running = true;
    auto reset_pacing=[&] {
        pacing.reset(); previous_counter=SDL_GetPerformanceCounter();
        const unsigned next_rate=refresh_rate();
        if(requested_rate(menu->settings) && (!next_rate || !active_rate))
            SDL_SetRenderVSync(renderer,next_rate?0:native_vsync);
        active_rate=next_rate;
        presentation_pacing.set_rate(active_rate);
        presentation_pacing.reset(host_seconds(previous_counter));
        flight_effects.reset();flight_interpolation.reset();sprite_motion.reset();original_aircraft.reset();aircraft_exhaust_layer.reset();aircraft_effects_layer.reset();
        profile_camera_motion=profile_aircraft_motion=profile_authored_motion=profile_aligned_exhaust=0;
        profile_start=previous_counter;profile_frames=profile_displays=0;profile_core=profile_present=0;
        performance={};last_sprite_frame=UINT64_MAX;profile_filter=0;profile_scene=0;profile_crt=0;profile_audio=0;filter_frames=0;
    };
    auto sync_audio=[&] {audio_output->pause(game.paused());};
    sync_audio();
    uint64_t last_shader_frame=UINT64_MAX;
    auto apply_pending_shader=[&] {
        if(!pending_shader_settings)return;
        const auto requested=*pending_shader_settings;pending_shader_settings.reset();
        const auto previous=accepted_settings;const bool previous_native=native_shader_backend;
#if defined(__APPLE__) || defined(AB2_NATIVE_VULKAN_SPRITES)
        const bool wants_native=requested.crt==Frontend::Crt::retroarch;
#else
        const bool wants_native=false;
#endif
        bool rebuilt=false,loaded=false;
        audio_output->pause(true);audio_output->clear();
        try {
            if(wants_native!=native_shader_backend) {rebuilt=true;rebuild_renderer(wants_native,requested);}
            if(requested.crt==Frontend::Crt::retroarch) {
                if(!slang_renderer)slang_renderer=std::make_unique<Frontend::NativeSlang>(renderer,window);
                if(!slang_renderer->load(requested.shader_preset,requested.shader_runtime))
                    throw std::runtime_error(slang_renderer->error());
                loaded=true;
            } else slang_renderer.reset();
            applying_shader_settings=true;
            const bool applied=menu->apply(requested);applying_shader_settings=false;
            if(!applied)throw std::runtime_error(std::string("Shader presentation settings unavailable: ")+SDL_GetError());
            menu->settings=requested;
            menu->shader_status=requested.crt==Frontend::Crt::retroarch?
                "ACTIVE: "+std::filesystem::path(requested.shader_preset).filename().string():"";
            last_shader_frame=UINT64_MAX;
        } catch(const std::exception& error) {
            applying_shader_settings=false;
            const std::string failure=error.what();
            auto restored=previous;
            // A failed preset reload keeps its accepted chain. A backend
            // replacement needs fresh renderer textures and a restored chain.
            if(rebuilt)rebuild_renderer(previous_native,restored);
            if(restored.crt==Frontend::Crt::retroarch && (rebuilt || loaded)) {
                if(!slang_renderer)slang_renderer=std::make_unique<Frontend::NativeSlang>(renderer,window);
                if(!slang_renderer->load(restored.shader_preset,restored.shader_runtime)) {
                    restored.crt=Frontend::Crt::off;rebuild_renderer(false,restored);
                }
            }
            applying_shader_settings=true;
            if(!menu->apply(restored))throw std::runtime_error(std::string("Display rollback failed: ")+SDL_GetError());
            applying_shader_settings=false;menu->settings=restored;
            menu->shader_status=failure;menu->notice="SHADER UNAVAILABLE";
            std::cerr<<"RetroArch shader unavailable: "<<failure<<"; previous game display restored.\n";
        }
        audio_output->clear();reset_pacing();sync_audio();
    };
    auto update_title=[&] {
        const auto title=game.custom_stage_active()?"AfterBurner2-Recomp — Custom Stage: "+game.custom_stage_definition()->name+" (F5 to retry)":game.shuffled()?"AfterBurner2-Recomp — Shuffle (F5 retries this order)":practice.stage()?"AfterBurner2-Recomp — Practice from Stage "+std::to_string(practice.stage())+" (F5 to retry)":std::string("AfterBurner2-Recomp");
        SDL_SetWindowTitle(window,(title+(game.paused()?" — Paused (P to resume)":"")).c_str());
    };
    auto restart_board=[&](unsigned selected_practice=0,bool return_arcade=false,const Shuffle::Plan* new_shuffle=nullptr,std::shared_ptr<CustomStage::StagePackage> new_custom=nullptr,
            PlusMode challenge=PlusMode::off) {
        if(!selected_practice && !return_arcade && !new_shuffle && !new_custom)
            challenge=menu->challenge.mode;
        if(challenge==PlusMode::replay)return_arcade=true;
        else if(challenge!=PlusMode::off)selected_practice=1;
        bool retry_custom=game.custom_stage_active() && !selected_practice && !return_arcade && !new_shuffle && !new_custom;
        const bool retry_mission=retry_custom && menu->mission.active;
        const bool retry_shuffle=game.shuffled() && !selected_practice && !return_arcade && !new_shuffle && !new_custom;
        if(retry_custom && active_stage_package) {
            // Retrying re-reads the stage and its assets, so edits show up on F5.
            // A broken edit keeps the last good stage playable.
            try {
                auto reloaded=Frontend::load_stage_package(active_stage_package->source,active_stage_package->extra_assets);
                CustomStage::RomView check(roms,reloaded->definition);
                active_stage_music=Frontend::decode_stage_music(*reloaded);
                new_custom=std::move(reloaded);
                retry_custom=false;
            } catch(const std::exception& error) {
                std::cerr<<"Custom stage reload failed, retrying the loaded version: "<<error.what()<<std::endl;
                menu->custom_stage_error=error.what();
            }
        }
        const auto target=return_arcade?0:selected_practice?selected_practice:practice.stage();
        if((target || new_shuffle || retry_shuffle || new_custom || retry_custom) && recording)throw std::runtime_error("Enhanced gameplay unavailable while recording");
        if(wide_renderer)wide_renderer->reset();feedback->restart();input_manager->block();music_player->restarted();
        if(slang_renderer)slang_renderer->invalidate();last_shader_frame=UINT64_MAX;
        audio_output->pause(true);audio_output->clear();
        const auto switches=challenge==PlusMode::replay?menu->playback.dips:Frontend::dip_switches(menu->settings);
        // Follow hidden boot music events without queueing hidden playback.
        auto* playback=music_player->output;music_player->output=nullptr;
        try {
            if(new_custom || retry_custom) {
                if(new_custom) {
                    // Run mutators from the command line come on top of the stage's own.
                    CustomStage::Definition definition=new_custom->definition;
                    if(!run_mutators.empty()) {
                        const auto own=definition.mutators;
                        definition.mutators=run_mutators;
                        definition.apply_mutators();
                        definition.mutators.insert(definition.mutators.begin(),own.begin(),own.end());
                    }
                    game.start_custom_stage(definition);
                    active_stage_package=new_custom;
                    custom_stage_renderer->set_package(active_stage_package);
                } else game.retry_custom_stage();
                configure_scene_art(active_stage_package.get());
                game.set_dip_switches(switches);practice={};start_stage=0;
                std::cout<<"Custom stage compiled: "<<game.custom_stage_definition()->name
                         <<" (slot "<<game.custom_stage_definition()->slot<<")"<<std::endl;
                startup();
            }
            else if(new_shuffle || retry_shuffle) {
                if(new_shuffle)game.start_shuffle(*new_shuffle);else game.retry_shuffle();
                game.set_dip_switches(switches);practice={};start_stage=0;
                const auto* plan=game.shuffle_plan();
                std::cout<<"Shuffle seed "<<plan->seed<<": ";
                for(unsigned i=0;i<plan->stages.size();++i)std::cout<<(i?",":"")<<plan->stages[i];
                std::cout<<std::endl;
                startup();
            }
            else if(target)practice.start(game,target,switches,[&]{SDL_PumpEvents();take_audio();game.take_feedback();});
            else {
                practice.arcade(game,switches);
                if(return_arcade)start_stage=0;
                if(recording)recording=std::make_unique<PhysicalRecording>(recording_path+".restart"+std::to_string(++recording_session),roms,game.dip_switches());
                if(start_stage)startup();
            }
        } catch(...) {music_player->output=playback;throw;}
        music_player->output=playback;
        menu->challenge={};
        if(challenge!=PlusMode::off){
            const auto state=game.run_status();
            menu->challenge.begin(challenge,state.lives,state.score,switches,settings_path);
        }
        if(challenge!=PlusMode::replay)menu->playback={};
        if(retry_mission)menu->mission.begin(menu->mission.index,menu->mission.campaign,game.run_status().lives);
        else menu->mission={};
        menu->active_practice_stage=practice.stage();
        menu->shuffle_active=game.shuffled();
        menu->custom_stage_label=game.custom_stage_active()?"CUSTOM: "+game.custom_stage_definition()->name.substr(0,18):"";
        if(!game.custom_stage_active()) {
            active_stage_package.reset();active_stage_music.reset();
            custom_stage_renderer->set_package(nullptr);
            music_player->set_stage_music(nullptr);
        }
        audio_output->clear();
        reset_pacing();sync_audio();
        update_title();
    };
    // --- Custom stage loading from the menu ---
    std::vector<std::string> stage_sources;
    std::vector<std::string> stage_assets=stage_asset_args;
    std::string opened_stage_path;
    const auto stage_search_roots=[&] {
        std::vector<std::filesystem::path> search{"custom_stages","assets/custom_stages","assets/custom_stages/packs"};
        if(!settings_path.empty())search.push_back(std::filesystem::path(settings_path).parent_path()/"custom_stages");
        return search;
    };
    const auto stage_display_name=[](const std::string& source) {
        const auto name=CustomStage::path_utf8(CustomStage::utf8_path(source).filename());
        return name.empty()?source:name;
    };
    auto refresh_stage_list=[&] {
        const auto previous=stage_sources.empty()?std::string{}:stage_sources[menu->custom_stage_index%stage_sources.size()];
        stage_sources=CustomStage::StagePackage::discover(stage_search_roots());
        if(!opened_stage_path.empty()) {
            stage_sources.erase(std::remove(stage_sources.begin(),stage_sources.end(),opened_stage_path),stage_sources.end());
            stage_sources.insert(stage_sources.begin(),opened_stage_path);
        }
        // Built-in presets stay available in packages that ship no stage files.
        for(const char* preset:{"refuel","carrier-landing","runway-landing","jungle-landing","runway-takeoff","carrier-takeoff","jungle-takeoff","canyon-combat"})
            stage_sources.emplace_back(preset);
        menu->custom_stage_names.clear();
        for(const auto& source:stage_sources)menu->custom_stage_names.push_back(stage_display_name(source));
        const auto found=std::find(stage_sources.begin(),stage_sources.end(),previous);
        menu->custom_stage_index=found==stage_sources.end()?0:unsigned(found-stage_sources.begin());
    };
    auto refresh_stage_assets=[&] {
        menu->custom_stage_assets.clear();
        for(const auto& asset:stage_assets)menu->custom_stage_assets.push_back(stage_display_name(asset));
    };
    auto stage_dialog=std::make_shared<StageDialogState>();
    auto begin_stage_dialog=[&](StageDialogKind kind) {
        std::lock_guard lock(stage_dialog->mutex);
        if(stage_dialog->active || stage_dialog->reply)return false;
        stage_dialog->active=true;stage_dialog->kind=kind;
        return true;
    };
    menu->refresh_custom_stages=[&]{refresh_stage_list();refresh_stage_assets();};
#ifndef SDL_PLATFORM_ANDROID
    menu->open_stage_editor=[&]{
        namespace fs=std::filesystem;
        fs::path path="assets/custom_stages/editor/index.html";
        std::error_code ec;
        if(!fs::is_regular_file(path,ec)){
            if(const char* base=SDL_GetBasePath())path=fs::path(base)/path;
        }
        path=fs::absolute(path,ec);
        if(ec || !fs::is_regular_file(path,ec)){menu->notice="STAGE EDITOR FILES MISSING";return;}
        const auto bytes=path.generic_u8string();
        std::string url=bytes.starts_with(u8"/")?"file://":"file:///";
        constexpr char hex[]="0123456789ABCDEF";
        for(unsigned char c:bytes){
            if((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') ||
                c=='/' || c==':' || c=='-' || c=='.' || c=='_' || c=='~')url+=char(c);
            else {url+='%';url+=hex[c>>4];url+=hex[c&15];}
        }
        menu->notice=SDL_OpenURL(url.c_str())?"SAVE JSON THEN USE OPEN STAGE FILE":"COULD NOT OPEN EDITOR";
    };
    menu->choose_replay_folder=[&]{
        if(!begin_stage_dialog(StageDialogKind::replay_folder))return;
        SDL_ShowOpenFolderDialog(stage_dialog_result,new std::weak_ptr(stage_dialog),window,nullptr,false);
    };
#endif
    menu->open_stage_file=[&] {
        if(!begin_stage_dialog(StageDialogKind::stage_path))return;
        static const SDL_DialogFileFilter filters[]{{"Custom stage","json;zip"}};
        SDL_ShowOpenFileDialog(stage_dialog_result,new std::weak_ptr(stage_dialog),window,filters,1,nullptr,false);
    };
    menu->open_stage_folder=[&] {
        if(!begin_stage_dialog(StageDialogKind::stage_path))return;
        SDL_ShowOpenFolderDialog(stage_dialog_result,new std::weak_ptr(stage_dialog),window,nullptr,false);
    };
    menu->add_assets_folder=[&] {
        if(!begin_stage_dialog(StageDialogKind::assets_path))return;
        SDL_ShowOpenFolderDialog(stage_dialog_result,new std::weak_ptr(stage_dialog),window,nullptr,false);
    };
    menu->add_assets_zip=[&] {
        if(!begin_stage_dialog(StageDialogKind::assets_path))return;
        static const SDL_DialogFileFilter filters[]{{"Asset pack ZIP","zip"}};
        SDL_ShowOpenFileDialog(stage_dialog_result,new std::weak_ptr(stage_dialog),window,filters,1,nullptr,false);
    };
    menu->clear_stage_assets=[&]{stage_assets.clear();refresh_stage_assets();menu->notice="ASSET PACKS CLEARED";};
    // Android document pickers return content:// URIs. Copy the pack into private
    // storage first, since a stage's files must stay readable by path afterwards.
    const auto local_stage_path=[&](const std::string& picked) {
#ifdef SDL_PLATFORM_ANDROID
        if(picked.starts_with("content:")) {
            const auto folder=std::filesystem::path(settings_path).parent_path()/"custom_stages";
            std::filesystem::create_directories(folder);
            const auto destination=Frontend::unused_import_path(folder,"imported-stage",".zip");
            Frontend::copy_import(picked,destination,512ull*1024*1024);
            return CustomStage::path_utf8(destination);
        }
#endif
        return picked;
    };
    auto start_selected_stage=[&](bool mission=false) {
        if(recording){menu->notice="UNAVAILABLE WHILE RECORDING";return;}
        if(!mission && stage_sources.empty())return;
        auto source=mission?std::string("assets/custom_stages/packs/")+Frontend::Missions::routes[menu->briefing_index].folder:
                                  stage_sources[menu->custom_stage_index%stage_sources.size()];
        // Validate everything before touching the current run, so a bad stage
        // leaves it intact and reports the problem in the menu.
        std::shared_ptr<CustomStage::StagePackage> package;
        std::shared_ptr<const Frontend::DecodedMusic> music;
        try {
            if(mission){
#ifdef SDL_PLATFORM_ANDROID
                // The package loader needs ordinary paths for relative artwork.
                const auto root=private_content_root/"bundled-missions";
                const auto manifest=root/"missions.txt";
                std::filesystem::create_directories(root);
                Frontend::copy_import("assets/custom_stages/missions.txt",manifest,65536);
                std::ifstream entries(manifest);
                const std::string prefix=std::string(Frontend::Missions::routes[menu->briefing_index].folder)+"/";
                for(std::string entry;std::getline(entries,entry);){
                    if(!entry.starts_with(prefix))continue;
                    const auto relative=CustomStage::normalize_asset_path(entry);
                    std::filesystem::create_directories((root/relative).parent_path());
                    Frontend::copy_import("assets/custom_stages/packs/"+relative,root/relative,16*1024*1024);
                }
                source=CustomStage::path_utf8(root/Frontend::Missions::routes[menu->briefing_index].folder);
#else
                if(!std::filesystem::is_directory(source))
                    if(const char* base=SDL_GetBasePath())source=CustomStage::path_utf8(std::filesystem::path(base)/source);
#endif
            }
            package=Frontend::load_stage_package(source,mission?std::vector<std::string>{}:stage_assets);
            CustomStage::RomView check(roms,package->definition);
            music=Frontend::decode_stage_music(*package);
        } catch(const std::exception& error) {
            std::cerr<<"Custom stage failed to load: "<<source<<": "<<error.what()<<std::endl;
            menu->custom_stage_error=error.what();menu->notice="STAGE FAILED TO LOAD";return;
        }
        menu->custom_stage_error.clear();
        active_stage_music=std::move(music);
        menu->close(game);
        restart_board(0,false,nullptr,package);
        if(mission)menu->mission.begin(menu->briefing_index,menu->linked,game.run_status().lives);
    };
    auto menu_action=[&](Frontend::NativeMenu::Action action) {
        using Action=Frontend::NativeMenu::Action;
        if(action==Action::time_attack || action==Action::survival || action==Action::playback){
            if(recording){menu->notice="UNAVAILABLE WHILE RECORDING";return;}
            const auto mode=action==Action::playback?PlusMode::replay:
                action==Action::time_attack?PlusMode::attack:PlusMode::survival;
            if(mode==PlusMode::replay){
                auto replay=menu->replays.at(menu->selection());
                replay.read(PhysicalRecording::identity(roms),true);
                if(!replay.error.empty()){menu->notice=replay.error;return;}
                menu->playback=std::move(replay);
            }
            menu->close(game);
            restart_board(1,false,nullptr,nullptr,mode);
            return;
        }
        if(action==Frontend::NativeMenu::Action::launch_mission){start_selected_stage(true);return;}
        if(action==Frontend::NativeMenu::Action::exit_mission){
            menu->close(game);restart_board(0,true);menu->open(game);sync_audio();return;
        }
        if(action==Frontend::NativeMenu::Action::custom_stage){start_selected_stage();return;}
        if(action==Frontend::NativeMenu::Action::shuffle) {
            if(recording){menu->notice="UNAVAILABLE WHILE RECORDING";return;}
            const auto plan=Shuffle::generate(game.stage_count(),std::random_device{}());
            menu->close(game);restart_board(0,false,&plan);return;
        }
        if(action==Frontend::NativeMenu::Action::practice || action==Frontend::NativeMenu::Action::arcade) {
            if(recording){menu->notice="UNAVAILABLE WHILE RECORDING";return;}
            menu->close(game);
            restart_board(menu->practice_stage,action==Frontend::NativeMenu::Action::arcade);return;
        }
        if(action==Frontend::NativeMenu::Action::restart || action==Frontend::NativeMenu::Action::retry_mission) {menu->close(game);restart_board();return;}
        if(action==Frontend::NativeMenu::Action::quit) {running=false;return;}
        if(action==Frontend::NativeMenu::Action::close || action==Frontend::NativeMenu::Action::start) {
            menu->close(game);
            // A settings edit can capture the plain menu background at this
            // same paused frame. Recompose the enhanced scene when it closes.
            if(slang_renderer)slang_renderer->invalidate();
            // Enter the arcade at its current cold-board frame. Only explicit
            // --boot-to-flight/--stage requests supply automatic coin/start.
            input_manager->block();reset_pacing();sync_audio();
            update_title();
        }
    };
    if(practice_start_stage){menu->practice_stage=practice_start_stage;restart_board(practice_start_stage);}
    if(shuffle_start){const auto plan=Shuffle::generate(game.stage_count(),shuffle_seed?*shuffle_seed:std::random_device{}());restart_board(0,false,&plan);}
    if(initial_custom_stage){
        CustomStage::RomView check(roms,initial_custom_stage->definition);
        active_stage_music=Frontend::decode_stage_music(*initial_custom_stage);
        restart_board(0,false,nullptr,initial_custom_stage);
    }
    while (running)
    {
        if(frame_timings.enabled())frame_timings.begin(timing_phases());
        if(wide_renderer)wide_renderer->profile_scene(frame_timings.enabled());
        music_player->poll();music_player->update_preview();
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
#ifdef SDL_PLATFORM_ANDROID
            // Android remote Back and Menu use consumer keycodes.
            if(event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) {
                if(event.key.key==SDLK_AC_BACK)event.key.key=SDLK_ESCAPE;
                if(event.key.key==SDLK_MENU)event.key.key=SDLK_F1;
                if(event.key.key==SDLK_SELECT)event.key.key=SDLK_RETURN;
            }
            if(event.type==SDL_EVENT_WILL_ENTER_BACKGROUND || event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
                touch.clear();
                menu_finger.reset();
                // Bounded Android checks must report an interrupted prefix,
                // rather than waiting indefinitely in the paused frontend.
                if(frame_limit){running=false;continue;}
                if(!menu->is_open())menu->open(game);
                feedback->stop();reset_pacing();sync_audio();
            }
            if(event.type==SDL_EVENT_DID_ENTER_FOREGROUND) {reset_pacing();sync_audio();}
            if(event.type==SDL_EVENT_RENDER_DEVICE_RESET || event.type==SDL_EVENT_RENDER_TARGETS_RESET) {
                rebuild_renderer(false,menu->settings);reset_pacing();continue;
            }
#endif
            const bool touch_menu=!menu->is_open() && touch.event(event,touch_aspect());
            if(touch_menu && !menu->is_open()) {
                touch.clear();menu->open(game);reset_pacing();sync_audio();continue;
            }
            if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST){music_player->stop_preview();audio_output->clear();}
            if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED){
                flight_effects.reset();flight_interpolation.reset();sprite_motion.reset();original_aircraft.reset();
                aircraft_exhaust_layer.reset();aircraft_effects_layer.reset();
            }
            if(event.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event.type==SDL_EVENT_WINDOW_DISPLAY_CHANGED)
                update_display_audio();
            if(event.type==SDL_EVENT_WINDOW_DISPLAY_CHANGED)reset_pacing();
            feedback->event(event);
            if(input_manager->event(event))continue;
            if (event.type == SDL_EVENT_QUIT)
                running = false;
            if(menu->is_open()) {
                if(touch.enabled) {
                    if(event.type==SDL_EVENT_FINGER_DOWN && !menu_finger) {
                        menu_finger=event.tfinger.fingerID;
                        menu_touch_y=menu_scroll_y=event.tfinger.y;menu_touch_moved=false;
                    }
                    if(event.type==SDL_EVENT_FINGER_MOTION && menu_finger && *menu_finger==event.tfinger.fingerID) {
                        menu_touch_moved|=std::abs(event.tfinger.y-menu_touch_y)>.035f;
                        if(std::abs(event.tfinger.y-menu_scroll_y)>.07f) {
                            menu_action(menu->key(event.tfinger.y<menu_scroll_y?SDLK_DOWN:SDLK_UP));
                            menu_scroll_y=event.tfinger.y;
                        }
                    }
                    if(event.type==SDL_EVENT_FINGER_UP && menu_finger && *menu_finger==event.tfinger.fingerID) {
                        if(!menu_touch_moved) {
                            int w,h;SDL_GetWindowSize(window,&w,&h);float x,y;
                            if(SDL_RenderCoordinatesFromWindow(renderer,event.tfinger.x*w,event.tfinger.y*h,&x,&y))
                                menu_action(menu->pointer(x,y,true));
                        }
                        menu_finger.reset();
                    }
                    if(event.type==SDL_EVENT_FINGER_CANCELED)menu_finger.reset();
                }
                touch.clear();
                if(auto key=input_manager->menu_key(event))menu_action(menu->key(key));
                if(event.type==SDL_EVENT_KEY_DOWN && (!event.key.repeat || event.key.key==SDLK_UP || event.key.key==SDLK_DOWN))
                    menu_action(menu->key(event.key.key));
                if(event.type==SDL_EVENT_MOUSE_WHEEL)menu_action(menu->key(event.wheel.y>0?SDLK_UP:SDLK_DOWN));
                if(event.type==SDL_EVENT_MOUSE_MOTION || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    SDL_ConvertEventToRenderCoordinates(renderer,&event);
                    if(event.type==SDL_EVENT_MOUSE_WHEEL)menu_action(menu->key(event.wheel.y>0?SDLK_UP:SDLK_DOWN));
                if(event.type==SDL_EVENT_MOUSE_MOTION) menu_action(menu->pointer(event.motion.x,event.motion.y,false));
                    else if(event.button.button==SDL_BUTTON_LEFT)menu_action(menu->pointer(event.button.x,event.button.y,true));
                }
                continue;
            }
            if((event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && (event.key.key==SDLK_ESCAPE || event.key.key==SDLK_F1)) || (event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button==SDL_GAMEPAD_BUTTON_GUIDE)) {
                menu->open(game);reset_pacing();sync_audio();continue;
            }
            if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key==SDLK_F11) {
#ifdef _WIN32
                audio_output->pause(true);
#endif
                menu->fullscreen_toggle();reset_pacing();
#ifdef _WIN32
                sync_audio();
#endif
                continue;
            }
            if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key==SDLK_F3) {
                menu->stats_toggle();reset_pacing();continue;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key == SDLK_F5)
            {
                restart_board();
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key == SDLK_P)
            {
                feedback->stop();input_manager->block();game.set_paused(!game.paused());
                sync_audio();
                reset_pacing();
                update_title();
            }
        }

        if (!running) break;
        std::optional<FileDialogReply> sprite_reply;
        {
            std::lock_guard lock(sprite_dialog->mutex);
            sprite_reply=std::exchange(sprite_dialog->reply,std::nullopt);
        }
        if(sprite_reply && !sprite_reply->cancelled){
            if(!sprite_reply->error.empty())menu->notice="SPRITE FILE DIALOG UNAVAILABLE";
            else menu->select_sprite_pack(sprite_reply->path);
        }
        std::optional<FileDialogReply> shader_reply;
        {
            std::lock_guard lock(shader_dialog->mutex);
            shader_reply=std::move(shader_dialog->reply);shader_dialog->reply.reset();
        }
        if(shader_reply) {
            if(!shader_reply->error.empty())menu->shader_status="FILE DIALOG: "+shader_reply->error;
            else if(!shader_reply->cancelled) {
                auto candidate=menu->settings;candidate.shader_preset=shader_reply->path;candidate.crt=Frontend::Crt::retroarch;
                pending_shader_settings=std::move(candidate);
            }
        }
#ifdef SDL_PLATFORM_ANDROID
        if(auto imported=content_imports->poll()) {
            auto message=imported->cancelled?"IMPORT CANCELLED":std::to_string(imported->imported)+" IMPORTED";
            if(imported->failed)message+=" / "+std::to_string(imported->failed)+" FAILED";
            if(!imported->content.error.empty())message+=" - "+imported->content.error;
            if(imported->kind==Frontend::AndroidContentImports::Kind::music){music_player->refresh();music_player->notice=message;}
            else {menu->shader_library=Frontend::imported_shader_presets(private_content_root/"shaders");
                menu->import_status=message+(imported->content.error.empty() && !imported->cancelled?" - SLANG PLAYBACK UNAVAILABLE":"");}
        }
#endif
        apply_pending_shader();
        std::optional<StageDialogReply> stage_reply;
        {
            std::lock_guard lock(stage_dialog->mutex);
            stage_reply=std::move(stage_dialog->reply);stage_dialog->reply.reset();
        }
        if(stage_reply) {
            if(!stage_reply->error.empty())menu->notice="FILE DIALOG: "+stage_reply->error;
            else if(!stage_reply->cancelled) try {
                const auto picked=local_stage_path(stage_reply->path);
                if(stage_reply->kind==StageDialogKind::replay_folder){
                    replay_folder=std::filesystem::path(picked);
                    if(menu->page()==Frontend::NativeMenu::Page::replays)menu->reload_replays();
                }else if(stage_reply->kind==StageDialogKind::assets_path) {
                    // Reject an unreadable pack now, rather than when the stage starts.
                    CustomStage::AssetMounts probe;probe.add(picked);
                    stage_assets.erase(std::remove(stage_assets.begin(),stage_assets.end(),picked),stage_assets.end());
                    stage_assets.push_back(picked);refresh_stage_assets();
                    menu->notice="ADDED "+stage_display_name(picked);
                } else {
                    opened_stage_path=picked;
                    stage_sources.clear();refresh_stage_list();
                    menu->custom_stage_index=0;
                    menu->custom_stage_error.clear();
                    menu->notice="SELECTED "+stage_display_name(picked);
                }
            } catch(const std::exception& error) {
                std::cerr<<"Custom stage selection failed: "<<error.what()<<std::endl;
                menu->custom_stage_error=error.what();menu->notice="COULD NOT OPEN SELECTION";
            }
        }
        // A stage's own track only applies inside its slot; the run then continues
        // into arcade stages that use their normal music.
        music_player->set_stage_music(game.custom_stage_in_slot()?active_stage_music:nullptr);
        if(input_manager->menu_pressed()) {
            if(menu->is_open())menu_action(menu->key(SDLK_ESCAPE));
            else {menu->open(game);reset_pacing();sync_audio();}
        }
        const bool wants_cockpit=audio_output->settings.profile!=Frontend::AudioProfile::original;
        game.explosion_distance(wants_cockpit&&audio_output->settings.explosion_distance);
        if(wants_cockpit!=cockpit_enabled){game.capture_cockpit(wants_cockpit);cockpit_enabled=wants_cockpit;}
        game.capture_feedback(feedback->settings.enabled);
        feedback->update(game.paused() || menu->is_open());
        const bool recovery=menu->mission.active && menu->mission.index==Frontend::Missions::carrier;
        const bool interactive=!menu->challenge.active();
        game.set_interactive_tanker(interactive && menu->settings.interactive_tanker);
        game.set_interactive_runway(interactive && menu->settings.interactive_runway);
        game.set_interactive_carrier(interactive && (recovery || menu->settings.interactive_carrier));

        // Presentation can run between complete board
        // frames. Only a board deadline may latch input or advance devices.
        frame_timings.end_segment(Segment::events);
        const bool separate_presentation=active_rate && !game.paused();
        const double sample_time=host_seconds(SDL_GetPerformanceCounter());
        const bool display_slot=separate_presentation && presentation_pacing.display_due(sample_time);
        const bool board_due=!game.paused() && (!separate_presentation ||
            presentation_pacing.board_due(sample_time));
        GameControls input;
        if(board_due || game.paused())input=input_manager->read(menu->is_open());
        if(board_due && !menu->is_open() && input_manager->focused)touch.merge(input,touch_aspect());
        frame_timings.end_segment(Segment::input);
        if (board_due)
        {
            const bool measure=profile || frame_timings.enabled() || menu->settings.stats!=Frontend::Stats::off;
            const auto core_start=measure ? SDL_GetPerformanceCounter() : 0;
            const double scene_before=primary_scene_ms;
            if(menu->challenge.mode==PlusMode::replay)
                input=menu->playback.inputs.at(menu->challenge.frames);
            advance(input);
            if(stage_sprite_log.is_open() && (all_sprites || game.custom_stage_in_slot())) {
                for(const auto& seen:stage_sprite_frames.observe(game.published_sprites(),game.current_rom(),all_sprites)) {
                    char line[64];
                    std::snprintf(line,sizeof(line),"0x%05x,%u,%u,%u,",unsigned(seen.frame),seen.palette,seen.width,seen.height);
                    stage_sprite_log<<line<<game.info().number<<'\n'<<std::flush;
                }
            }
            const auto cues=game.take_feedback();
            unsigned refill_delay=0;
            if(std::any_of(cues.sequence_events.begin(),cues.sequence_events.end(),[](const auto& cue){return cue.cue==Feedback::SequenceCue::refill;})){
                const auto playback=audio_output->status();
                refill_delay=Frontend::refill_audio_delay_ms(playback.buffered,playback.pending,playback.ready);
            }
            feedback->consume(cues,SDL_GetTicks(),refill_delay);
            feedback->update(!input_manager->focused);
            const double scene_elapsed=primary_scene_ms-scene_before;
            profile_scene+=scene_elapsed;
            if(measure) profile_core+=(SDL_GetPerformanceCounter()-core_start)*1000.0/counter_frequency-scene_elapsed;
            ++profile_frames;
            // Playback owns bounded queues and never clocks the emulated board.
            const auto audio_start=measure ? SDL_GetPerformanceCounter() : 0;
            take_audio();
            if(measure)profile_audio+=(SDL_GetPerformanceCounter()-audio_start)*1000.0/counter_frequency;
            if(menu->challenge.active() && menu->challenge.observe(game.run_status(),game.stage_position(),menu->playback.count)){
                menu->show_plus_result(game);
                input_manager->block();touch.clear();reset_pacing();sync_audio();
            }else if(menu->mission.observe(game)){
                menu->show_results(game);
                input_manager->block();touch.clear();reset_pacing();sync_audio();
            }
            ++simulated_frames;
            if (frame_limit && simulated_frames >= frame_limit)
                running = false;
        }

        frame_timings.end_segment(Segment::simulation);
        const bool draw_frame=!separate_presentation || display_slot || !running;
        bool shader_active=false,shader_cached=false;
        uint64_t present_end{};
        if(draw_frame) {
            auto planes=game.sprite_presentation();auto scene=game.sprite_scene();
            Presentation::WideScene::View wide;
            unsigned render_width=SCREEN_WIDTH;bool wide_ready=false;
            if(wide_renderer){const auto scene_start=SDL_GetPerformanceCounter();auto captured=game.wide_scene();if(!integrated_scene&&captured.ready)wide_renderer->render(captured.clips,captured.info.number,menu->settings.ground,Frontend::is_wide(menu->settings),menu->settings.hud==Frontend::Hud::original,
                    environment_art && menu->settings.detailed_horizon && game.custom_stage_sky().active);
                wide=wide_renderer->view();wide_ready=wide.ready;
                if(wide_ready){render_width=wide.width;planes={wide.background,wide.sprites,wide.protection,true};scene={wide.heads,wide.fragments,true};}
                else planes.ready=false;
                profile_scene+=(SDL_GetPerformanceCounter()-scene_start)*1000.0/counter_frequency;
            }
            Presentation::FlightMotion motion;
            if(separate_presentation && motion_capture(menu->settings) && wide_ready){
                flight_interpolation.publish(game.info().number,wide.flight);
                motion=flight_interpolation.sample(presentation_pacing.board_phase(sample_time));
                sprite_motion.publish(game.info().number,motion.remaining,wide.enemies,wide.enemies_above_player);
            } else {flight_interpolation.reset();sprite_motion.reset();}

            const auto& landing=game.rearm_hud();
            if(landing.finale&&landing.phase!=Rearm::Phase::complete){
                motion.aircraft_x+=std::clamp(landing.localizer,-2.f,2.f)*16.f;
                motion.aircraft_y-=landing.glideslope*11.f;
            }

            const bool composed=(accelerated_sprites() || menu->settings.sprites!=Frontend::SpriteFilter::none || menu->settings.clouds || menu->settings.trails || menu->settings.explosions || menu->settings.afterburner || menu->settings.ground || wide_ready) && planes.ready && !menu->is_open();
            if(composed) {
                Frontend::NativeCustomStage::Planes sky_planes{planes.background,planes.sprites,scene.heads,scene.fragments};
                if(custom_stage_renderer->composite_sky(game,sky_planes,render_width,SCREEN_HEIGHT,
                        wide_ready && (enemy_renderer || aircraft_renderer->available()))) {
                    planes.background=sky_planes.background;planes.sprites=sky_planes.sprites;
                    scene.heads=sky_planes.heads;scene.fragments=sky_planes.fragments;
                }
            }
            if(composed && wide_ready && (menu->settings.flight_effects || aircraft_renderer->available())){
                flight_effects.publish(game.info().number,menu->settings.flight_effects,wide.flight.camera,
                    wide.player,wide.enemies,wide.enemies_above_player,
                    [&](const auto& draw){return aircraft_renderer->flight_anchors(draw);});
                flight_effects.vibrate(motion);
                if(last_sprite_frame!=game.info().number)
                    planes.background=flight_effects.refract(planes.background,render_width);
            }else flight_effects.reset();
            if(!composed){
                const auto frame = game.frame().pixels;
                for(size_t i=0;i<frame.size();++i){const auto p=frame[i];texture_pixels[i]=0xff000000u|uint32_t(p.r)<<16|uint32_t(p.g)<<8|p.b;}
                if(!menu->is_open())custom_stage_renderer->composite_sky_raster(game,texture_pixels,SCREEN_WIDTH,SCREEN_HEIGHT);
                if(!SDL_UpdateTexture(texture,nullptr,texture_pixels.data(),SCREEN_WIDTH*4))throw std::runtime_error(SDL_GetError());
            }
            frame_timings.end_segment(Segment::prepare);
            SDL_SetRenderViewport(renderer,nullptr);
            SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
            const uint64_t shader_frame=game.info().number;
            const bool reset_shader_history=last_shader_frame!=UINT64_MAX && shader_frame<last_shader_frame;
            if(reset_shader_history && slang_renderer)slang_renderer->invalidate();
            shader_active=menu->settings.crt==Frontend::Crt::retroarch && slang_renderer && slang_renderer->available();
            shader_cached=shader_active && !slang_renderer->needs_frame(shader_frame);
            bool shader_capture=false;
            if(shader_active && !shader_cached) {
                const auto started=SDL_GetPerformanceCounter();
                shader_capture=slang_renderer->begin(Frontend::viewport_width(menu->settings),shader_frame);
                profile_crt+=(SDL_GetPerformanceCounter()-started)*1000.0/counter_frequency;
                if(!shader_capture)menu->shader_status=slang_renderer->error();
                else {SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);}
            }
            if(!shader_cached) {
                if(composed) {
                    auto sprite_filter=menu->settings.sprites;
#ifdef AB2_NATIVE_VULKAN_SPRITES
                    // Slang takes native rows. Exact 3:1 point/pixel-art reduction
                    // samples ScaleFX's unchanged centre subpixel, so its four
                    // analysis passes and expanded output cannot affect this input.
                    if(vulkan_scaler && shader_capture && render_width==Frontend::viewport_width(menu->settings) &&
                        menu->settings.scaling!=Frontend::Scaling::linear && sprite_filter==Frontend::SpriteFilter::scalefx)
                        sprite_filter=Frontend::SpriteFilter::none;
#endif
                    const auto factor=Frontend::sprite_factor(sprite_filter);
                    if(!accelerated_sprites() && (!sprite_texture || sprite_texture_factor!=factor))
                        throw std::runtime_error("Sprite texture configuration lost");
                    if(last_sprite_frame!=game.info().number || last_sprite_filter!=sprite_filter) {
                        const auto filter_start=SDL_GetPerformanceCounter();

                        const unsigned cloud_alpha=menu->settings.clouds?Presentation::cloud_opacity:255,trail_alpha=menu->settings.trails?112:255,explosion_alpha=menu->settings.explosions?Presentation::explosion_opacity:255,afterburner_alpha=menu->settings.afterburner?Presentation::afterburner_opacity:255;
                        if(gpu_scaler) {
                            sprite_texture=gpu_scaler->compose(planes.background,planes.sprites,render_width,SCREEN_HEIGHT,sprite_filter,planes.protected_pixels,scene.heads,scene.fragments,cloud_alpha,trail_alpha,explosion_alpha,afterburner_alpha);
                            if(!Frontend::apply_texture_settings(sprite_texture,menu->settings))throw std::runtime_error(SDL_GetError());
#ifdef __APPLE__
                        } else if(metal_scaler) {
                            sprite_texture=metal_scaler->compose(planes.background,planes.sprites,render_width,SCREEN_HEIGHT,sprite_filter,planes.protected_pixels,scene.heads,scene.fragments,cloud_alpha,trail_alpha,explosion_alpha,afterburner_alpha);
                            if(!Frontend::apply_texture_settings(sprite_texture,menu->settings))throw std::runtime_error(SDL_GetError());
#elif defined(AB2_NATIVE_VULKAN_SPRITES)
                        } else if(vulkan_scaler) {
                            sprite_texture=vulkan_scaler->compose(planes.background,planes.sprites,render_width,SCREEN_HEIGHT,sprite_filter,planes.protected_pixels,scene.heads,scene.fragments,cloud_alpha,trail_alpha,explosion_alpha,afterburner_alpha,shader_capture);
                            if(!Frontend::apply_texture_settings(sprite_texture,menu->settings))throw std::runtime_error(SDL_GetError());
#endif
                        } else {
                            auto foreground=planes.sprites,background=planes.background;
                            if(scene.ready){effect_background.assign(planes.background.begin(),planes.background.end());effect_pixels.resize(planes.sprites.size());for(size_t i=0;i<effect_pixels.size();++i)effect_pixels[i]=Presentation::foreground(scene.fragments,scene.heads[i],cloud_alpha,trail_alpha,&effect_background[i],explosion_alpha,afterburner_alpha);foreground=effect_pixels;background=effect_background;}
                            const auto pixels=sprite_scaler.compose(background,foreground,render_width,SCREEN_HEIGHT,sprite_filter,planes.protected_pixels);
                            if(!SDL_UpdateTexture(sprite_texture,nullptr,pixels.data(),render_width*factor*4))throw std::runtime_error(SDL_GetError());
                        }
                        profile_filter+=(SDL_GetPerformanceCounter()-filter_start)*1000.0/counter_frequency;
                        ++filter_frames;
                        last_sprite_frame=game.info().number;
                        last_sprite_filter=sprite_filter;
                    }
                    if(!Frontend::draw_camera(renderer,sprite_texture,render_width,wide.flight.camera,motion))
                        throw std::runtime_error(SDL_GetError());
                } else {SDL_FRect center{float((Frontend::viewport_width(menu->settings)-SCREEN_WIDTH)/2),0,float(SCREEN_WIDTH),float(SCREEN_HEIGHT)};SDL_RenderTexture(renderer, texture, nullptr, &center);}
                frame_timings.end_segment(Segment::composite);
                if(composed && wide_ready){
                    const unsigned viewport=Frontend::viewport_width(menu->settings);
                    if(auto* layer=custom_stage_renderer->object_layer())
                        if(!Frontend::draw_camera(renderer,layer,render_width,wide.flight.camera,motion))
                            throw std::runtime_error(SDL_GetError());
                    flight_effects.draw(renderer,viewport,wide.flight.camera,motion);
                    hud_renderer->draw_scoreboard(wide.scoreboard);
                    const auto profile_hd_draws=[&](const auto& scene){
                        if(profile)for(const auto& draw:scene.draws){
                            const auto shift=sprite_motion.offset(draw,0,nullptr);
                            if(shift.x || shift.y)moving_roots.insert(draw.root_frame_address);
                            const auto mask=scene.visibility.subspan(draw.mask_offset,(draw.bottom-draw.top+1)*draw.mask_width);
                            if(std::any_of(mask.begin(),mask.end(),[](uint8_t value){return value!=0;}))
                                enemy_draws_seen.emplace(draw.root_frame_address,draw.frame_address,draw.flip_x,draw.flip_y);
                        }
                    };
                    if(enemy_renderer && !wide.enemies.draws.empty()){
                        const Frontend::CameraTransform camera(viewport,wide.flight.camera,motion);
                        // The built-in strip runs through 36% of the hull width.
                        // Keep the jet and the native tire smoke on the same axis.
                        float deck_offset=0;
                        if((landing.finale || (menu->settings.interactive_carrier &&
                            !menu->challenge.active() && game.stage_position()==23)) &&
                           menu->settings.hd_carrier_sprites &&
                           (menu->settings.sprite_pack.empty() || menu->settings.sprite_pack=="hd")){
                            for(const auto& d:wide.enemies.draws)
                                if(d.root_frame_address==0x19c70 && !d.flip_x)
                                    deck_offset=std::max(0.f,.14f*d.width-3.f);
                        }
                        enemy_renderer->draw(wide.enemies,viewport,0,0,motion.camera_moving()?&camera:nullptr,
                            motion.remaining?&sprite_motion:nullptr,flight_effects.wing_axis(),deck_offset);
                        if(deck_offset && landing.finale && landing.phase!=Rearm::Phase::complete)
                            Frontend::RearmHud::deck_lights(renderer,wide.enemies,viewport,deck_offset);
                        profile_hd_draws(wide.enemies);
                    }
                    original_aircraft.draw(renderer,wide.original_aircraft,viewport,game.info().number,motion);
                    aircraft_renderer->draw(wide.player,viewport,motion.aircraft_x,motion.aircraft_y);
                    flight_effects.draw_airframe(renderer,viewport,motion);
                    aircraft_effects_layer.draw_effects(renderer,wide.player_effects,viewport,game.info().number,wide.flight.camera,motion);
                    if(enemy_renderer && !wide.enemies_above_player.draws.empty()){
                        const Frontend::CameraTransform camera(viewport,wide.flight.camera,motion);
                        enemy_renderer->draw(wide.enemies_above_player,viewport,0,0,motion.camera_moving()?&camera:nullptr,motion.remaining?&sprite_motion:nullptr,flight_effects.wing_axis());
                        profile_hd_draws(wide.enemies_above_player);
                    }
                    if(enemy_renderer && !wide.hd_exhaust.draws.empty()){
                        enemy_renderer->draw(wide.hd_exhaust,viewport,motion.aircraft_x,motion.aircraft_y);
                        profile_hd_draws(wide.hd_exhaust);
                    }
                    aircraft_exhaust_layer.draw(renderer,wide.attached_exhaust,viewport,game.info().number,motion);
                    frame_timings.end_segment(Segment::hd);
                    hud_renderer->draw(wide.hud,menu->settings.hud,viewport,motion_capture(menu->settings) || menu->settings.flight_effects);
                    profile_camera_motion+=motion.camera_moving();
                    profile_aircraft_motion+=motion.aircraft_moving();
                    profile_authored_motion+=motion.aircraft_moving() && wide.flight.aircraft.authored;
                    profile_aligned_exhaust+=wide.exhaust_aligned;
                }
                if(shader_capture) {
                    const auto started=SDL_GetPerformanceCounter();
                    if(!slang_renderer->end(shader_frame,1.0/GameSession::frame_seconds,
                            GameSession::frame_seconds*1000000.0,reset_shader_history))
                        menu->shader_status=slang_renderer->error();
                    profile_crt+=(SDL_GetPerformanceCounter()-started)*1000.0/counter_frequency;
                    last_shader_frame=shader_frame;
                }
            } else {
                const auto started=SDL_GetPerformanceCounter();slang_renderer->draw_cached();
                profile_crt+=(SDL_GetPerformanceCounter()-started)*1000.0/counter_frequency;
                if(!slang_renderer->error().empty())menu->shader_status=slang_renderer->error();
            }
            const auto crt_start=SDL_GetPerformanceCounter();
            if(menu->settings.crt!=Frontend::Crt::retroarch && !crt_renderer->draw(menu->settings)) {
                std::cerr<<"CRT display unavailable; switching Off: "<<SDL_GetError()<<'\n';
                menu->settings.crt=Frontend::Crt::off;crt_renderer->clear();menu->notice="CRT DISPLAY UNAVAILABLE";
                accepted_settings.crt=Frontend::Crt::off;
            }
            profile_crt+=(SDL_GetPerformanceCounter()-crt_start)*1000.0/counter_frequency;
            SDL_Rect safe_area{int((Frontend::viewport_width(menu->settings)-SCREEN_WIDTH)/2),0,SCREEN_WIDTH,SCREEN_HEIGHT};
            SDL_SetRenderViewport(renderer,&safe_area);

            if(menu->is_open())menu->draw();
            else {custom_stage_renderer->draw_overlays(game,Frontend::viewport_width(menu->settings));Frontend::CustomStageHud::draw(renderer,game);Frontend::ConditionsHud::draw(renderer,game.conditions_view(),[&](const std::string& s,float x,float y,SDL_Color c,float k){menu->overlay_text(s,x,y,c,k);});Frontend::BossHud::draw(renderer,game.boss_view(),[&](const std::string& s,float x,float y,SDL_Color c,float k){menu->overlay_text(s,x,y,c,k);});Frontend::RearmHud::draw(renderer,game.rearm_hud(),0,[&](const std::string& s,float x,float y,SDL_Color c,float k){menu->overlay_text(s,x,y,c,k);});menu->draw_stats(performance,game.paused());if(!game.rearm_hud().carrier)menu->draw_practice_status();}
            if(!menu->is_open())touch.draw(renderer);
            if(!frame_preview.empty() && frame_limit && simulated_frames>=frame_limit) {
                SDL_SetRenderViewport(renderer,nullptr);
                auto* preview=SDL_RenderReadPixels(renderer,nullptr);
                if(!preview || !SDL_SaveBMP(preview,frame_preview.c_str())) throw std::runtime_error(SDL_GetError());
                SDL_DestroySurface(preview);frame_preview.clear();
            }
            frame_timings.end_segment(Segment::overlays);
            // Submit on evenly spaced boundaries. Board work varies considerably
            // between slots, especially when only every second slot advances it.
            if(display_slot && running && !game.paused()){
                const double wait=presentation_pacing.display_deadline()-host_seconds(SDL_GetPerformanceCounter());
                if(wait>0)SDL_DelayPrecise(Uint64(wait*1e9));
            }
            const auto present_start=SDL_GetPerformanceCounter();
            frame_timings.end_segment(Segment::display_wait,present_start);
            SDL_RenderPresent(renderer);
            ++profile_displays;
            present_end=SDL_GetPerformanceCounter();
            profile_present+=(present_end-present_start)*1000.0/counter_frequency;
        } else present_end=SDL_GetPerformanceCounter();
        frame_timings.end_work();
        {
            if (game.paused())
            {
                SDL_Delay(10);
                previous_counter = SDL_GetPerformanceCounter();
            }
            else if(separate_presentation)
            {
                if(running) {
                    const double delay=presentation_pacing.next_deadline()-host_seconds(SDL_GetPerformanceCounter());
                    if(delay>0)SDL_DelayPrecise(Uint64(delay*1e9));
                }
                previous_counter=SDL_GetPerformanceCounter();
            }
            else
            {
                uint64_t counter = present_end;
                // Bound catch-up after a suspended window or debugger pause.
                pacing.elapsed(pacing_seconds((counter - previous_counter) / counter_frequency));
                previous_counter = counter;
                if (pacing.delay()>0)
                {
                    for (;;)
                    {
                        counter = SDL_GetPerformanceCounter();
                        const double elapsed = (counter - previous_counter) / counter_frequency;
                        const double remaining = pacing.delay(elapsed);
                        if (remaining <= 0.0)
                        {
                            pacing.waited(pacing_seconds(elapsed));
                            previous_counter = counter;
                            break;
                        }
                        if (remaining > 0.0045)
                            SDL_Delay(1);
                    }
                }
                pacing.presented();
            }
            if(frame_timings.enabled())frame_timings.finish(game.info().number,game.paused(),present_end,previous_counter,timing_phases());
            const auto now=previous_counter;
            const double seconds=(now-profile_start)/counter_frequency;
            if(seconds>=1.0 && profile_displays) {
                performance={profile_frames/seconds,profile_displays/seconds,seconds*1000/profile_displays,
                    profile_frames?profile_core/profile_frames:0,profile_present/profile_displays,
                    filter_frames?profile_filter/filter_frames:0};
                if(profile && !game.paused()) {
                    const auto audio=audio_output->status();
                    // Window title changes can block the Mac event loop and
                    // contaminate the next timing sample. Keep console stats.
                    if(!frame_timings.enabled()){
                        const auto title=std::string("AfterBurner2-Recomp — simulation ")+std::to_string(profile_frames/seconds)+" FPS";
                        SDL_SetWindowTitle(window,title.c_str());
                    }
                    std::cout<<"Application performance: simulation_fps="<<profile_frames/seconds
                             <<" display_fps="<<profile_displays/seconds
                             <<" filter_submit_ms="<<(filter_frames?profile_filter/filter_frames:0)
                             <<" board_ms="<<(profile_frames?profile_core/profile_frames:0)
                             <<" audio_submit_ms="<<(profile_frames?profile_audio/profile_frames:0)
                             <<" wide_scene_ms="<<profile_scene/profile_displays
                             <<" scene_renderer="<<(wide_renderer?(integrated_scene?"integrated":"snapshot"):"native")
                             <<" crt_submit_ms="<<profile_crt/profile_displays
                             <<" crt_cache_bytes="<<crt_renderer->cached_bytes()
                             <<" crt_rebuilds="<<crt_renderer->rebuilds()
                             <<" shader="<<(shader_active?(shader_cached?"cached":"active"):"off")
                             <<" shader_parameters="<<(slang_renderer?slang_renderer->parameters().size():0)
                             <<" present_wait_ms="<<profile_present/profile_displays
                             <<" audio_buffer_ms="<<audio.buffered*1000
                             <<" audio_pending_ms="<<audio.pending*1000
                             <<" audio_peak_buffer_ms="<<audio.peak_buffered*1000
                             <<" audio_peak_pending_ms="<<audio.peak_pending*1000
                             <<" interpolated_camera="<<profile_camera_motion
                             <<" interpolated_aircraft="<<profile_aircraft_motion
                             <<" interpolated_authored="<<profile_authored_motion
                             <<" aligned_exhaust="<<profile_aligned_exhaust
                             <<" audio_underruns="<<audio.underruns
                             <<" audio_sdl_priming="<<audio.sdl_priming
                             <<" audio_reprimes="<<audio.reprimes
                             <<" audio_recoveries="<<audio.recoveries<<'\n';
                }
                profile_start=now; profile_frames=profile_displays=0; profile_core=profile_present=0; profile_filter=0;profile_scene=0;profile_crt=0;profile_audio=0;filter_frames=0;
                profile_camera_motion=profile_aircraft_motion=profile_authored_motion=profile_aligned_exhaust=0;
            }
        }
    }

    if(profile && enemy_renderer) {
        for(unsigned root:moving_roots)
            std::cout<<"Interpolated HD root=0x"<<std::hex<<root<<std::dec<<'\n';
        for(const auto& [root,frame,flip_x,flip_y]:enemy_draws_seen)
            std::cout<<"Enemy HD draw root=0x"<<std::hex<<root<<" frame=0x"<<frame<<std::dec
                     <<" flip_x="<<flip_x<<" flip_y="<<flip_y<<'\n';
    }
    music_player->output=nullptr;menu->audio=nullptr;audio_output.reset();

#ifdef SDL_PLATFORM_ANDROID
    content_imports.reset();
#endif
    shader_dialog.reset();slang_renderer.reset();custom_stage_renderer.reset();menu.reset();aircraft_renderer.reset();enemy_renderer.reset();crt_renderer.reset();hud_renderer.reset();feedback.reset();input_manager.reset();music_player.reset();
    original_aircraft.release();aircraft_exhaust_layer.release();aircraft_effects_layer.release();
    if(!accelerated_sprites())SDL_DestroyTexture(sprite_texture);
    release_sprite_scalers();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    if(gpu_device)SDL_DestroyGPUDevice(gpu_device);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
catch(const std::exception& error)
{
    std::cerr << "X-Board host stopped: " << error.what() << '\n';
    SDL_Quit();
    return 1;
}
