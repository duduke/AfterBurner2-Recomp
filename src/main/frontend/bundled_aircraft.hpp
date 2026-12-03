#pragma once

#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include "frontend/aircraft_pack.hpp"

namespace Frontend {

inline std::filesystem::path bundled_aircraft(const std::filesystem::path& manifest,
        [[maybe_unused]] const std::filesystem::path& settings_file) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::is_regular_file(manifest,ec)) return manifest;
    if (const char* base=SDL_GetBasePath()) {
        const auto path=fs::path(base)/manifest;
        if (fs::is_regular_file(path,ec)) return path;
    }
#ifdef SDL_PLATFORM_ANDROID
    // APK assets are SDL streams. Materialize only the selected pack for
    // AircraftPack's path validation and ordinary PNG loading.
    const auto cache=settings_file.parent_path()/"bundled-sprites";
    const auto copy=[&](const fs::path& relative) {
        size_t bytes{};
        std::unique_ptr<void,decltype(&SDL_free)> data(SDL_LoadFile(relative.generic_string().c_str(),&bytes),SDL_free);
        if(!data || !bytes || bytes>16u*1024*1024)
            throw std::runtime_error("Bundled sprite asset unavailable: "+relative.generic_string());
        const auto destination=cache/relative;
        fs::create_directories(destination.parent_path());
        std::ofstream out(destination,std::ios::binary|std::ios::trunc);
        out.write(static_cast<const char*>(data.get()),std::streamsize(bytes));
        out.close();
        if(!out)throw std::runtime_error("Cannot cache sprite asset: "+relative.generic_string());
    };
    copy(manifest);
    for(const auto& pose:AircraftPack::read(cache/manifest))
        copy(manifest.parent_path()/pose.image_path);
    return cache/manifest;
#else
    throw std::runtime_error("Sprite pack unavailable: "+manifest.generic_string());
#endif
}
}
