#pragma once

// Guidance for the interactive landing and tanker sequences
// (engine/interactive_rearm.hpp). Drawn in the 320x224 safe area after the
// game picture, before the menu. Read-only: it never touches the board.

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include "engine/interactive_rearm.hpp"

namespace Frontend {

class RearmHud {
public:
    using Text = std::function<void(const std::string&, float, float, SDL_Color, float)>;

    static void draw(SDL_Renderer* renderer, const Rearm::Hud& hud, unsigned, const Text& text) {
        if (!renderer || hud.kind == Rearm::Kind::none && hud.grade == Rearm::Grade::none) return;
        SDL_BlendMode previous = SDL_BLENDMODE_NONE;
        SDL_GetRenderDrawBlendMode(renderer, &previous);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const bool showing_result = hud.grade != Rearm::Grade::none && hud.result_age < 3.2f;
        if (!showing_result) {
            if (hud.kind == Rearm::Kind::landing) landing(renderer, hud, text);
            else if (hud.kind == Rearm::Kind::refuel) refuel(renderer, hud, text);
        } else {
            result(renderer, hud, text);
        }
        SDL_SetRenderDrawBlendMode(renderer, previous);
    }

    // Lights follow the built-in carrier artwork through its five zoom levels.
    static void deck_lights(SDL_Renderer* r,const auto& scene,unsigned viewport,float deck_offset){
        for(const auto& d:scene.draws){
            if(d.root_frame_address!=0x019c70 || d.width<64 || d.flip_y)continue;
            SDL_BlendMode previous{};
            SDL_GetRenderDrawBlendMode(r,&previous);
            SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
            const float radius=std::clamp(d.width*.0024f,.38f,1.f);
            auto lamp=[&](float u,float v,SDL_Color c){
                const float x=(float(viewport)-320)*.5f+deck_offset+d.x+(d.flip_x?1-u:u)*d.width;
                const float y=d.y+v*d.height;
                if(y<d.top || y>=d.bottom)return;
                color(r,c,55);fill(r,x-2*radius,y-2*radius,4*radius,4*radius);
                color(r,c,240);fill(r,x-radius,y-radius,2*radius,2*radius);
            };
            for(int i=0;i<=8;++i){
                const float t=i/8.f;
                const float v=.306f+.413f*t;
                const auto c=i==8?green:i<4?white:cyan;
                lamp(.33f-.184f*t,v,c);
                lamp(.418f+.155f*t,v,c);
            }
            for(int i=1;i<8;++i)lamp(.146f+.427f*i/8,.719f,green);
            SDL_SetRenderDrawBlendMode(r,previous);
        }
    }

private:
    static constexpr float cx = 160.f, cy = 100.f;
    static constexpr SDL_Color green{96, 255, 140, 255}, amber{255, 196, 64, 255},
                               red{255, 80, 64, 255}, white{235, 245, 255, 255}, cyan{120, 220, 255, 255};

    static void color(SDL_Renderer* r, SDL_Color c, uint8_t a) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, a); }
    static void line(SDL_Renderer* r, float x0, float y0, float x1, float y1) { SDL_RenderLine(r, x0, y0, x1, y1); }
    static void thick(SDL_Renderer* r, float x0, float y0, float x1, float y1) {
        line(r, x0, y0, x1, y1);
        if (x0 == x1) line(r, x0 + 1, y0, x1 + 1, y1); else line(r, x0, y0 + 1, x1, y1 + 1);
    }
    static void box(SDL_Renderer* r, float x, float y, float w, float h) { SDL_FRect f{x, y, w, h}; SDL_RenderRect(r, &f); }
    static void fill(SDL_Renderer* r, float x, float y, float w, float h) { SDL_FRect f{x, y, w, h}; SDL_RenderFillRect(r, &f); }
    static void diamond(SDL_Renderer* r, float x, float y, float s) {
        line(r, x, y - s, x + s, y); line(r, x + s, y, x, y + s);
        line(r, x, y + s, x - s, y); line(r, x - s, y, x, y - s);
    }
    static void centered(const Text& text, const std::string& s, float y, SDL_Color c, float scale = 1.f) {
        text(s, cx - float(s.size()) * 4.f * scale, y, c, scale);
    }
    static void banner(SDL_Renderer* r, float y, float h) {
        SDL_SetRenderDrawColor(r, 0, 0, 0, 120);
        fill(r, 40.f, y, 240.f, h);
    }
    static bool blink(const Rearm::Hud& h, unsigned period = 16) { return (h.frame / period) % 2 == 0; }

    static void carrier_final(SDL_Renderer* r,const Rearm::Hud& h,const Text& text){
        // Keep the ship and aircraft unobstructed. The ball indicates actual
        // height relative to the green datum. The lower caret predicts drift.
        constexpr SDL_Color navy{4,19,32,255};
        const bool flare=h.phase==Rearm::Phase::flare;
        const float y=h.finale?55.f:157.f;
        const bool slow=h.airspeed<h.airspeed_low,fast=h.airspeed>h.airspeed_high;
        const auto speed_color=slow||fast?amber:green;
        color(r,navy,190);
        fill(r,8,58,54,61);fill(r,258,58,54,61);fill(r,88,y-17,144,28);
        color(r,cyan,174);
        fill(r,8,58,54,1);fill(r,258,58,54,1);
        text("SPEED",15,64,cyan,1);
        char speed[12];std::snprintf(speed,sizeof speed,"%3d",int(std::lround(h.airspeed)));
        text(speed,17,77,speed_color,1.5f);
        color(r,white,100);line(r,14,96,55,96);
        color(r,green,205);fill(r,28,95,13,3);
        color(r,speed_color,255);
        fill(r,14+std::clamp((h.airspeed-104)*.64f,0.f,40.f),92,2,9);
        text(slow?"ADD":fast?"EASE":"SET",23,106,speed_color,1);
        text(flare?"SINK":"GLIDE",265,64,cyan,1);
        color(r,green,235);
        for(int i=0;i<3;++i){
            fill(r,262+i*5,91,4,2);fill(r,294+i*5,91,4,2);
        }
        const float ball=92-std::clamp(flare?(.61f-h.sink)*2:h.glideslope,-1.f,1.f)*15;
        const auto lamp=(flare?h.sink>=1:h.glideslope<-.55f)?red:amber;
        color(r,lamp,66);fill(r,280,ball-4,10,9);
        color(r,lamp,255);fill(r,282,ball-2,6,5);
        color(r,white,235);fill(r,283,ball-1,4,2);
        const bool lined=std::abs(h.localizer)<.35f;
        const float x=cx+std::clamp(h.localizer,-1.4f,1.4f)*38;
        const float lead=cx+std::clamp(h.localizer+.35f*h.drift,-1.4f,1.4f)*38;
        color(r,white,120);line(r,104,y,216,y);
        for(int i=-4;i<=4;++i)fill(r,cx+i*13,y-2,1,5);
        color(r,green,235);fill(r,cx-1,y-5,3,11);
        color(r,cyan,235);line(r,lead-3,y+7,lead,y+4);line(r,lead,y+4,lead+3,y+7);
        color(r,lined?green:amber,255);diamond(r,x,y,4);
        centered(text,flare?"NO FLARE":"LINE UP",y-14,cyan);
        color(r,navy,191);fill(r,44,177,232,18);
        color(r,cyan,220);fill(r,44,194,232*h.closure,1);
        centered(text,h.detail,182,lined&&!slow&&!fast?white:amber);
    }

    static void landing(SDL_Renderer* r, const Rearm::Hud& h, const Text& text) {
        using P = Rearm::Phase;
        if (h.phase == P::complete) return;
        if (h.phase == P::service || h.phase == P::departure || h.phase == P::rollout) {
            if (h.throttle_gate) {
                // Throttle gauge: push it to the top to launch.
                const float top = 70.f, height = 60.f;
                color(r, white, 120); box(r, 282.f, top, 12.f, height);
                color(r, green, 140); fill(r, 283.f, top + 1, 10.f, height * 0.1f);
                const float k = std::clamp(h.throttle, 0.f, 1.f);
                color(r, k >= 0.9f ? green : amber, 230);
                fill(r, 283.f, top + height - 1 - (height - 2) * k, 10.f, (height - 2) * k);
                text("THR", 276.f, top + height + 3, white, 1);
            }
            // High on the screen, clear of the aircraft rolling and lifting off below.
            if (*h.prompt) {
                banner(r, 58.f, 22.f);
                centered(text, h.prompt, 60.f, h.throttle_gate && blink(h, 12) ? amber : cyan);
                centered(text, h.detail, 70.f, white);
            }
            return;
        }
        if(h.carrier&&h.phase!=P::approach){
            carrier_final(r,h,text);
            return;
        }
        // Instrument landing box: needles point to where the glide path is.
        const bool on_loc = std::abs(h.localizer) < 0.35f, on_gs = std::abs(h.glideslope) < 0.35f;
        const float half = 26.f;
        color(r, white, 110);
        box(r, cx - half, cy - half, half * 2, half * 2);
        for (int i = -2; i <= 2; ++i) {
            if (!i) continue;
            fill(r, cx + i * half / 2.5f - 0.5f, cy + half + 2, 1.5f, 1.5f);
            fill(r, cx + half + 2, cy + i * half / 2.5f - 0.5f, 1.5f, 1.5f);
        }
        // Waterline symbol: where the aircraft is.
        color(r, white, 200);
        line(r, cx - 10, cy, cx - 4, cy); line(r, cx - 4, cy, cx - 2, cy + 3);
        line(r, cx - 2, cy + 3, cx, cy); line(r, cx, cy, cx + 2, cy + 3);
        line(r, cx + 2, cy + 3, cx + 4, cy); line(r, cx + 4, cy, cx + 10, cy);
        const float lx = cx - std::clamp(h.localizer, -1.2f, 1.2f) * half;
        color(r, on_loc ? green : amber, 235);
        thick(r, lx, cy - half + 3, lx, cy + half - 3);
        if (h.phase != P::approach) {
            const float gy = cy + std::clamp(h.glideslope, -1.2f, 1.2f) * half;
            color(r, on_gs ? green : amber, 235);
            thick(r, cx - half + 3, gy, cx + half - 3, gy);
        }
        text("LOC", cx - half - 2, cy - half - 10, on_loc ? green : amber, 1);
        if (h.phase != P::approach) text("G/S", cx + half - 22, cy - half - 10, on_gs ? green : amber, 1);

        // Airspeed with its landing band.
        const bool slow = h.airspeed < h.airspeed_low, fast = h.airspeed > h.airspeed_high;
        char spd[16];
        std::snprintf(spd, sizeof spd, "SPD %3d", int(std::lround(h.airspeed)));
        text(spd, 18.f, 64.f, fast || slow ? amber : green, 1);
        text(fast ? "THR BACK" : slow ? "ADD THR" : "IN BAND", 18.f, 74.f, fast || slow ? amber : green, 1);
        // Crosswind arrow.
        text(h.wind < 0 ? "<WIND" : "WIND>", 18.f, 90.f, white, 1);

        if (h.phase == P::flare) {
            // Sink meter: keep it out of the red.
            const float top = 70.f, height = 56.f;
            color(r, white, 110); box(r, 280.f, top, 10.f, height);
            color(r, red, 120); fill(r, 281.f, top + 1, 8.f, height * 0.25f);
            const float k = std::clamp(h.sink, 0.f, 1.4f) / 1.4f;
            color(r, k > 0.71f ? red : green, 230);
            fill(r, 281.f, top + height - 1 - (height - 2) * k, 8.f, (height - 2) * k);
            text("SINK", 272.f, top + height + 3, white, 1);
        }
        if (*h.prompt) {
            banner(r, 150.f, 22.f);
            const bool urgent = h.phase == P::flare;
            centered(text, h.prompt, 152.f, urgent && blink(h, 8) ? amber : cyan);
            centered(text, h.detail, 162.f, white);
        }
        if (h.carrier) text("CARRIER", 18.f, 106.f, cyan, 1);
    }

    static void refuel(SDL_Renderer* r, const Rearm::Hud& h, const Text& text) {
        using P = Rearm::Phase;
        if (h.phase == P::complete) return;
        // Fixed boom marker and the plane's receptacle, AC-style.
        const float scale = 22.f;
        const float bx = cx, by = 96.f;
        const float px = bx + std::clamp(h.offset_x, -2.f, 2.f) * scale;
        const float py = by - std::clamp(h.offset_y, -2.f, 2.f) * scale;
        const SDL_Color c = h.connected ? green : amber;
        color(r, white, 120);
        diamond(r, bx, by, scale * 0.55f);
        color(r, white, 60);
        diamond(r, bx, by, scale);
        color(r, c, 240);
        line(r, px - 7, py, px - 3, py); line(r, px + 3, py, px + 7, py);
        line(r, px, py - 7, px, py - 3); line(r, px, py + 3, px, py + 7);
        box(r, px - 2, py - 2, 4, 4);
        if (!h.connected) { color(r, amber, 140); line(r, bx, by, px, py); }

        if (h.phase == P::transfer) {
            // Missiles transferred and time on station.
            const float w = 96.f, x = 14.f, y = 44.f;
            const float done = h.owed ? std::clamp(float(h.delivered) / float(h.owed), 0.f, 1.f) : 1.f;
            color(r, white, 110); box(r, x, y, w, 6);
            color(r, cyan, 220); fill(r, x + 1, y + 1, (w - 2) * done, 4);
            color(r, white, 110); box(r, x, y + 9, w, 4);
            color(r, h.time_left < 0.25f ? red : amber, 200); fill(r, x + 1, y + 10, (w - 2) * h.time_left, 2);
            char msl[24];
            std::snprintf(msl, sizeof msl, "MSL +%u/%u", h.delivered, h.owed);
            text(msl, x, y - 10, cyan, 1);
        }
        if (*h.prompt) {
            banner(r, 176.f, 22.f);
            centered(text, h.prompt, 178.f, h.connected ? green : (blink(h, 10) ? amber : white));
            centered(text, h.detail, 188.f, white);
        }
    }

    static void result(SDL_Renderer* r, const Rearm::Hud& h, const Text& text) {
        using G = Rearm::Grade;
        const SDL_Color c = h.grade == G::perfect || h.grade == G::full ? green :
                            h.grade == G::good ? cyan :
                            h.grade == G::crash || h.grade == G::missed ? red : amber;
        if(h.carrier){
            banner(r,36,37);
            centered(text,h.prompt,40,c,1.25f);
            centered(text,h.detail,54,white);
            for(unsigned i=1;i<=4;++i){
                color(r,i==h.wire?green:cyan,i==h.wire?255:110);
                fill(r,116+23*(i-1),67,19,i==h.wire?3:1);
            }
            return;
        }
        banner(r, 84.f, 40.f);
        const std::string title = h.prompt;
        const float scale = title.size() <= 14 ? 2.f : 1.f;
        centered(text, title, 88.f, c, scale);
        centered(text, h.detail, 88.f + 10.f * scale + 4.f, white);
    }
};

} // namespace Frontend
