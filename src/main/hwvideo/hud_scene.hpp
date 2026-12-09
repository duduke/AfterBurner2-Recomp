#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <span>

namespace Presentation {

// Text-plane inputs at one completed native partial-render frontier. Entries
// are the visible 40 columns of the 64-column hardware map, in row-major order.
// Their code, palette and priority bits retain the HWTiles interpretation.
// top..bottom is inclusive: a palette/text change may split an 8-pixel glyph.
struct HudClip {
    unsigned top{}, bottom{};
    std::array<uint16_t,40*28> entries{};
    // ARGB8888 pens for all eight 8-color text palettes. 0..63 are normal;
    // 64..127 are the corresponding hardware shadow-or-hilight effects pens.
    std::array<uint32_t,128> colors{};
    std::bitset<40*28> arcade_overlays;
};

// Shared digit and letter IDs also appear in the flight HUD. Match the
// controller and text cells so the arcade toggle replaces only overlay uses.
inline std::bitset<40*28> arcade_text_cells(std::span<const uint16_t> text,
        const std::bitset<512>& art,unsigned mode,unsigned death,unsigned top,unsigned bottom) {
    std::bitset<40*28> cells;
    if(art.none())return cells;
    const bool continuing=mode==0x10 && death>=8 && death<=10;
    for(unsigned row=top/8;row<=bottom/8;++row){
        // The initials picker at text offset $BBC spans rows 23 and 24.
        const bool ranking=mode==0x1a && row>=2 && row<=24;
        const bool continue_row=continuing && row>=7 && row<=20;
        if(!ranking && !continue_row && row!=19 && row!=23 && row!=26)continue;
        const auto code=[&](unsigned x){return text[row*64+24+x]&0x1ff;};
        const bool credit=row==26 && (
            (code(2)==0x24 && code(7)==0x29) ||
            (code(2)=='C' && code(8)=='S') ||
            (code(2)=='F' && code(10)=='Y'));
        for(unsigned x=0;x<40;++x){
            const unsigned id=code(x);
            if(!art[id])continue;
            if(ranking ||
               (continue_row &&
                ((id>=0x148 && id<=0x14b) || (id>=0x160 && id<=0x173) || (id>=0x182 && id<=0x1b5))) ||
               (row==23 && x>=15 && x<=25 && id==0x060+x-15) ||
               (row==19 && x>=11 && x<=27 && id==0x06b+x-11) ||
               (credit && x>=2 && x<=10))
                cells.set(row*40+x);
        }
    }
    return cells;
}

// Borrowed presentation data, valid until WideScene::render/reset. Occlusion
// uses native 320x224 coordinates regardless of the enhanced viewport width:
// 0 = normal pen, 1 = effects pen, 2 = hidden. Display-disabled rows are hidden
// and have no HudClip. An empty scene means the original text remains baked
// into the presentation raster, or no replacement frame has been rendered.
struct HudScene {
    std::span<const HudClip> clips;
    std::span<const uint8_t> occlusion;
};

// Category 1 text has hardware mark 8, so no sprite priority can cover it.
// Category 0 has mark 4, and only the top native priority-3 pixel can win.
// Tile priority marks cannot change either result (their union is below 4).
inline uint8_t hud_occlusion(uint16_t entry,uint16_t native_sprite) {
    if((entry&0x8000) || native_sprite==0xffff || ((native_sprite>>12)&3)!=3)return 0;
    return (native_sprite&0x400f)==0x400a ? 1 : 2;
}

}
