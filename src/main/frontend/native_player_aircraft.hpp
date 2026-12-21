#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <list>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "frontend/aircraft_pack.hpp"
#include "engine/custom_stage_assets.hpp"
#include "frontend/native_flight_motion.hpp"
#include "hwvideo/enemy_aircraft.hpp"
#include "hwvideo/player_aircraft.hpp"

namespace Frontend {
// Transparent artist art. All placement and ownership are supplied by the
// passive scene, never by frontend guesses about flight state or RAM.
class NativePlayerAircraft {
    struct SurfaceDelete {void operator()(SDL_Surface* p)const{SDL_DestroySurface(p);}};
    struct TextureDelete {void operator()(SDL_Texture* p)const{SDL_DestroyTexture(p);}};
    using Surface=std::unique_ptr<SDL_Surface,SurfaceDelete>;
    using Texture=std::unique_ptr<SDL_Texture,TextureDelete>;
    struct Reflections {
        std::shared_ptr<SDL_Surface> source;
        float width{},height{};
    };
    SDL_Renderer* renderer;
    bool software_renderer;
    Texture texture;
    Reflections texture_reflections;
    SDL_FRect extent{};
    std::string error;
    std::vector<AircraftPose> pack_poses;
    // An Advanced edit stages a second selection. Unchanged manifests
    // share their uploads until the old selection is released or restored.
    struct Upload {Texture texture;Reflections reflections;};
    struct Source {
        std::filesystem::path path;
        bool damage;
        size_t first,count,pixels;
    };
    std::vector<std::shared_ptr<Upload>> pack_textures;
    struct StageTexture {
        std::shared_ptr<Upload> upload;
        bool stretch;
    };
    std::map<unsigned,StageTexture> stage_textures;
    std::vector<Source> sources;
    std::vector<unsigned> roots;
    std::vector<Presentation::SpriteArtSelection> art_selections;
    struct RasterAxis {float scale{1};double offset{};};
    RasterAxis raster_x,raster_y;

    void read_raster_transform() {
        float sx{},sy{};int logical_width{},logical_height{};
        SDL_RendererLogicalPresentation mode{};SDL_FRect presentation{};SDL_Rect viewport{};
        if(!SDL_GetRenderScale(renderer,&sx,&sy) ||
           !SDL_GetRenderLogicalPresentation(renderer,&logical_width,&logical_height,&mode) ||
           !SDL_GetRenderLogicalPresentationRect(renderer,&presentation) || !SDL_GetRenderViewport(renderer,&viewport))
            throw std::runtime_error(SDL_GetError());
        if(mode!=SDL_LOGICAL_PRESENTATION_DISABLED) {
            sx*=presentation.w/logical_width;sy*=presentation.h/logical_height;
        } else presentation.x=presentation.y=0;
        if(!std::isfinite(sx) || !std::isfinite(sy) || sx<=0 || sy<=0)
            throw std::invalid_argument("Invalid aircraft renderer scale");
        // SDL's physical viewport starts at floor(viewport*current_scale +
        // logical_offset); presentation values are already output pixels.
        raster_x={sx,std::floor(viewport.x*sx+presentation.x)};
        raster_y={sy,std::floor(viewport.y*sy+presentation.y)};
    }
    static bool quantize_axis(float& destination,float& extent,RasterAxis axis) {
        // A physical pixel belongs to this half-open native strip precisely
        // when its center does. Shared endpoints therefore quantize equally;
        // neither empty cracks nor twice-blended seams can appear.
        // SDL scales rectangle coordinates in float before adding the
        // integer viewport offset. Promoting the multiplication to double
        // can move an exact pixel-center tie across the half-open boundary.
        const double first=std::ceil(axis.offset+destination*axis.scale-0.5);
        const double last=std::ceil(axis.offset+(destination+extent)*axis.scale-0.5);
        if(first>=last)return false;
        const double begin=(first-axis.offset)/axis.scale,span=(last-first)/axis.scale;
        // Keep the authored source interval: SDL's software copy truncates
        // source rectangles to integer texels. Inverse-adjusting the source
        // after destination quantization can change that crop by one texel,
        // shifting HD detail even though the intended adjustment was tiny.
        // Inverse division can round just below an exact physical endpoint.
        // One upward float ULP prevents SDL's integer copy truncation from
        // dropping that row/column.
        destination=std::nextafter(float(begin),INFINITY);
        extent=std::nextafter(float(span),INFINITY);
        return true;
    }

    // Only the SDL software backend needs mirrored pixels. Keep the
    // premultiplied source and materialize frequently used flips on demand.
    struct Mirror {std::weak_ptr<SDL_Surface> source;SDL_FlipMode flip;Texture texture;size_t pixels;};
    std::list<Mirror> mirrors;
    size_t mirrored_pixels{};
    static constexpr size_t mirror_budget=16*1024*1024; // 64 MiB RGBA per layer
    Reflections make_reflections(Surface rgba) {
        if(!software_renderer)return {};
        const float w=float(rgba->w),h=float(rgba->h);
        return {std::move(rgba),w,h};
    }
    SDL_Texture* mirror(const Reflections& variants,SDL_FlipMode flip) {
        for(auto it=mirrors.begin();it!=mirrors.end();++it){
            if(it->flip==flip && it->source.lock()==variants.source){
                mirrors.splice(mirrors.begin(),mirrors,it);
                return mirrors.front().texture.get();
            }
        }
        const auto& image=variants.source;
        const size_t pixels=size_t(image->w)*image->h;
        while(!mirrors.empty() && mirrored_pixels+pixels>mirror_budget){
            mirrored_pixels-=mirrors.back().pixels;
            mirrors.pop_back();
        }
        Surface reflected(SDL_DuplicateSurface(image.get()));
        if(!reflected || !SDL_FlipSurface(reflected.get(),flip))throw std::runtime_error(SDL_GetError());
        Texture uploaded(SDL_CreateTextureFromSurface(renderer,reflected.get()));
        if(!uploaded || !SDL_SetTextureBlendMode(uploaded.get(),SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
           !SDL_SetTextureScaleMode(uploaded.get(),SDL_SCALEMODE_LINEAR))throw std::runtime_error(SDL_GetError());
        mirrors.push_front({image,flip,std::move(uploaded),pixels});
        mirrored_pixels+=pixels;
        return mirrors.front().texture.get();
    }
    bool render_orientation(SDL_Texture* original,const Reflections& variants,
            const SDL_FRect& source,const SDL_FRect& destination,SDL_FlipMode flip) {
        auto sampled_source=source;auto sampled_destination=destination;auto* selected=original;
        // SDL's software CopyEx flip samples the logical one-row ownership
        // strip before output scaling. Cached authored-pixel reflections keep
        // linear HD sampling on the ordinary RenderTexture path instead.
        if(software_renderer && flip!=SDL_FLIP_NONE) {
            if(flip&SDL_FLIP_HORIZONTAL)sampled_source.x=variants.width-source.x-source.w;
            if(flip&SDL_FLIP_VERTICAL)sampled_source.y=variants.height-source.y-source.h;
            selected=mirror(variants,flip);flip=SDL_FLIP_NONE;
        }
        if(software_renderer) {
            if(!quantize_axis(sampled_destination.x,sampled_destination.w,raster_x) ||
               !quantize_axis(sampled_destination.y,sampled_destination.h,raster_y))return true;
        }
        return SDL_RenderTextureRotated(renderer,selected,&sampled_source,&sampled_destination,0,nullptr,flip);
    }

    void modulate(SDL_Texture* original,const Reflections& variants,SDL_FlipMode flip,uint32_t color,unsigned opacity) {
        auto* selected=software_renderer && flip!=SDL_FLIP_NONE?mirror(variants,flip):original;
        if(!SDL_SetTextureColorMod(selected,(((color>>16)&255)*opacity+127)/255,
            (((color>>8)&255)*opacity+127)/255,((color&255)*opacity+127)/255) ||
           !SDL_SetTextureAlphaMod(selected,opacity))throw std::runtime_error(SDL_GetError());
    }

    static bool valid_scene_item(const Presentation::PlayerAircraftDraw& item,
            const Presentation::PlayerAircraftScene& scene) {
        if(!item.width || !item.height || item.width>32768 || item.height>32768 ||
            item.top>item.bottom || item.bottom>=224 || item.mask_offset>scene.visibility.size())return false;
        const size_t count=item.mask_width?size_t(item.mask_width)*(item.bottom-item.top+1):320*224;
        return item.mask_width<=640 && scene.visibility.size()-item.mask_offset>=count;
    }
    static SDL_FRect sampling_rect(const AircraftPose& pose,const Presentation::PlayerAircraftDraw& item) {
        auto native_pivot=pose.registration.native_pivot;
        auto scale=pose.registration.pixels_per_native;
        unsigned base_width=pose.base_width,base_height=pose.base_height;
        const auto lod=std::find_if(pose.lods.begin(),pose.lods.end(),[&](const auto& entry){return entry.frame_address==item.frame_address;});
        // The ROM match owns actual LOD dimensions. An incompatible override
        // uses the base registration for both artwork and exhaust.
        if(lod!=pose.lods.end() && lod->native_pivot.x<=item.source_width && lod->native_pivot.y<=item.source_height) {
            native_pivot=lod->native_pivot;scale=lod->pixels_per_native;
            base_width=item.source_width;base_height=item.source_height;
        }
        return {pose.registration.art_pivot.x-native_pivot.x*scale.x,
            pose.registration.art_pivot.y-native_pivot.y*scale.y,base_width*scale.x,base_height*scale.y};
    }
    // Shared by all LODs. Padding lets each screen-aligned ownership
    // rectangle sample the rotated plume without rotating the clip itself.
    struct PlumeLayers {Texture gas,light;};
    std::array<PlumeLayers,2> plumes;
    void prepare_plume(unsigned phase){
        auto& texture=plumes[phase-1];
        if(texture.gas)return;
        constexpr int size=384;
        Surface image(SDL_CreateSurface(size,size,SDL_PIXELFORMAT_RGBA32));
        if(!image)throw std::runtime_error(SDL_GetError());
        const auto unit=[](float v){return std::clamp(v,0.f,1.f);};
        for(int y=0;y<size;++y){
            auto* row=static_cast<uint8_t*>(image->pixels)+y*image->pitch;
            const float t=((y+.5f)/size-.35f)/(phase==1?.33f:.35f);
            for(int x=0;x<size;++x){
                auto* pixel=row+x*4;
                const float r=std::abs((x+.5f)/size-.5f)/.036f;
                const float tip=unit((1-t)*1.75f);
                const float radius=.96f-.36f*t*t;
                const float edge=.11f+.44f*unit(t);
                const float core=unit(.5f+(radius-r)/(2*edge));
                const float halo=unit(1-r/2.15f);
                const float base=unit(1+t*13-r*r*.55f);
                const float alpha=base*tip*unit(core*.92f+halo*halo*.68f);
                const float heat=unit(1.24f-1.68f*t-.46f*r+.055f*std::cos(27*t+phase*2));
                pixel[0]=255;pixel[3]=uint8_t(255*alpha);
                pixel[1]=uint8_t(64+188*heat);
                pixel[2]=uint8_t(54+168*heat*heat);
            }
        }
        Texture next(SDL_CreateTextureFromSurface(renderer,image.get()));
        if(!next || !SDL_SetTextureBlendMode(next.get(),SDL_BLENDMODE_BLEND) ||
           !SDL_SetTextureScaleMode(next.get(),SDL_SCALEMODE_LINEAR))throw std::runtime_error(SDL_GetError());
        // Straight alpha keeps transparent corners from clearing the other
        // jet on SDL software. A narrower additive core lights the gas.
        for(int y=0;y<size;++y){
            auto* row=static_cast<uint8_t*>(image->pixels)+y*image->pitch;
            const float t=((y+.5f)/size-.35f)/.35f;
            for(int x=0;x<size;++x){
                auto* pixel=row+x*4;
                const float r=std::abs((x+.5f)/size-.5f)/.036f;
                pixel[3]=uint8_t(pixel[3]*unit(1.38f-1.15f*r)*unit(1.28f-1.3f*t));
            }
        }
        Texture light(SDL_CreateTextureFromSurface(renderer,image.get()));
        if(!light || !SDL_SetTextureBlendMode(light.get(),SDL_BLENDMODE_ADD) ||
           !SDL_SetTextureScaleMode(light.get(),SDL_SCALEMODE_LINEAR))throw std::runtime_error(SDL_GetError());
        texture={std::move(next),std::move(light)};
    }
    void draw_pack(const Presentation::PlayerAircraftScene& scene,unsigned viewport_width,float dx,float dy,
            const CameraTransform* camera_transform,const SpriteMotion* motion,SDL_FPoint wing_axis,float deck_offset) {
        const float origin=(viewport_width-320)*0.5f;
        for(const auto& item:scene.draws) {
            const auto* camera=item.screen_space?nullptr:camera_transform;
            auto shift=motion?motion->offset(item,origin,camera):SDL_FPoint{};
            const bool align_deck=deck_offset>0 && item.root_frame_address==0x19c70;
            if(align_deck)shift.x+=deck_offset;
            auto project=[&](float x,float y){
                auto p=camera->project(x,y);return SDL_FPoint{p.x+shift.x,p.y+shift.y};
            };
            const auto found=std::find_if(art_selections.begin(),art_selections.end(),[&](const auto& art){
                return art.matches(item.root_frame_address,item.palette,item.player_damage);
            });
            if(found==art_selections.end())continue;
            const size_t pose_index=size_t(found-art_selections.begin());
            const auto& pose=pack_poses[pose_index];
            if(!valid_scene_item(item,scene) || !item.source_width || !item.source_height ||
               item.source_width>4096 || item.source_height>4096)
                throw std::invalid_argument("Invalid registered aircraft rectangle or ownership mask");
            auto sample=sampling_rect(pose,item);
            auto bounds=pose.source;
            const Upload* upload=pack_textures[pose_index].get();
            const auto custom=stage_textures.find(item.root_frame_address);
            if(item.sea_surface && custom==stage_textures.end())continue;
            if(custom!=stage_textures.end() && !item.player_damage){
                upload=custom->second.upload.get();
                const auto* art=upload->texture.get();
                bounds={0,0,float(art->w),float(art->h)};
                sample={0,0,bounds.w,bounds.h};
                if(!custom->second.stretch){
                    const float ratio=std::max(bounds.w/item.source_width,bounds.h/item.source_height);
                    sample.w=item.source_width*ratio;
                    sample.h=item.source_height*ratio;
                    sample.x=(bounds.w-sample.w)/2;
                    sample.y=(bounds.h-sample.h)/2;
                }
            }
            // Player Vulcan art contains two rounds per cel. Keep the native
            // midpoint and depth, rotating their separation in screen space.
            const bool pair=item.palette==0x2f && custom==stage_textures.end() &&
                (item.root_frame_address==0x15950 || item.root_frame_address==0x15960 || item.root_frame_address==0x15970);
            const auto& jet=item.plume;
            const bool plume=jet.phase && jet.phase==found->plume_phase && custom==stage_textures.end();
            const auto [sample_x,sample_y,sample_width,sample_height]=sample;
            // Clip authored source bounds in normalized native coordinates.
            // Reflection is about the ROM frame, including its padding.
            float left=(bounds.x-sample_x)/sample_width,right=(bounds.x+bounds.w-sample_x)/sample_width;
            float top=(bounds.y-sample_y)/sample_height,bottom=(bounds.y+bounds.h-sample_y)/sample_height;
            if(item.flip_x){const float old=left;left=1-right;right=1-old;}
            if(item.flip_y){const float old=top;top=1-bottom;bottom=1-old;}
            // A mask also covers the displaced native sprite. Limit the
            // rotated UV transform to the actual plume to avoid edge clamping.
            const auto rect=plume?jet.bounds():Presentation::JetPlume::Bounds{};
            const float art_left=plume?rect.left:item.x+left*item.width;
            const float art_right=plume?rect.right:item.x+right*item.width;
            const float art_top=plume?rect.top:item.y+top*item.height;
            const float art_bottom=plume?rect.bottom:item.y+bottom*item.height;
            const auto reflected=SDL_FlipMode((item.flip_x?SDL_FLIP_HORIZONTAL:0)|(item.flip_y?SDL_FLIP_VERTICAL:0));
            auto* texture=upload->texture.get();
            if(item.row_tint_offset!=SIZE_MAX && (item.row_tint_offset>scene.row_tints.size() ||
                scene.row_tints.size()-item.row_tint_offset<item.bottom-item.top+1))
                throw std::invalid_argument("Invalid sprite palette rows");
            const auto tint_at=[&](unsigned row){
                return item.row_tint_offset==SIZE_MAX?item.tint:scene.row_tints[item.row_tint_offset+row-item.top];
            };
            const auto& reflections=upload->reflections;
            if(!plume && !camera && item.row_tint_offset==SIZE_MAX)modulate(texture,reflections,reflected,item.tint,item.opacity);
            float texture_width{},texture_height{};
            if(camera && !SDL_GetTextureSize(texture,&texture_width,&texture_height))
                throw std::runtime_error(SDL_GetError());
            const unsigned columns=item.mask_width?item.mask_width:320;
            const int mask_x=item.mask_width?item.mask_x:0;
            for(unsigned row=item.top;row<=item.bottom;) {
                const uint32_t color=tint_at(row);
                if(!camera && item.row_tint_offset!=SIZE_MAX)modulate(texture,reflections,reflected,color,item.opacity);
                const size_t offset=item.mask_offset+(item.mask_width?row-item.top:row)*columns;
                unsigned row_end=row+1;
                if(item.mask_width) {
                    // Equal adjacent ownership rows can share one rectangle,
                    // including subpixel art on the smallest distance frames.
                    const auto first=scene.visibility.subspan(offset,columns);
                    while(row_end<=item.bottom && tint_at(row_end)==color && std::equal(first.begin(),first.end(),
                            scene.visibility.begin()+offset+(row_end-row)*columns))++row_end;
                }
                for(unsigned column=0;column<columns;) {
                    if(!scene.visibility[offset+column]){++column;continue;}
                    unsigned end=column+1;
                    while(end<columns && scene.visibility[offset+end])++end;
                    // Move the deck texture under the fixed screen-space mask.
                    // Tire smoke and HUD cutouts must stay at their native pixels.
                    const float slide=align_deck?deck_offset:0.f;
                    const float x0=std::max(float(int(column)+mask_x)-slide,art_left);
                    const float x1=align_deck && end==columns?art_right:
                        std::min(float(int(end)+mask_x)-slide,art_right);
                    const float y0=std::max(float(row),art_top),y1=std::min(float(row_end),art_bottom);
                    if(x0>=x1 || y0>=y1){column=end;continue;}
                    if(plume){
                        const float vx=jet.tail.x-jet.mouth.x,vy=jet.tail.y-jet.mouth.y;
                        const float inv=.35f/(vx*vx+vy*vy);
                        const float a=item.opacity/255.f;
                        const auto vertex=[&](float x,float y){
                            const float u=x-jet.mouth.x,v=y-jet.mouth.y;
                            const float s=.5f+(u*vy-v*vx)*inv,t=.35f+(u*vx+v*vy)*inv;
                            return SDL_Vertex{{origin+x+dx,y+dy},{1,1,1,a},{std::clamp(s,0.f,1.f),std::clamp(t,0.f,1.f)}};
                        };
                        const SDL_Vertex vertices[]{vertex(x0,y0),vertex(x1,y0),vertex(x0,y1),vertex(x1,y1)};
                        constexpr int indices[]{0,1,2,1,3,2};
                        const auto& layers=plumes[jet.phase-1];
                        if(!SDL_RenderGeometry(renderer,layers.gas.get(),vertices,4,indices,6) ||
                           !SDL_RenderGeometry(renderer,layers.light.get(),vertices,4,indices,6))
                            throw std::runtime_error(SDL_GetError());
                    }else {
                        float u0=(x0-item.x)/item.width,u1=(x1-item.x)/item.width;
                        float v0=(y0-item.y)/item.height,v1=(y1-item.y)/item.height;
                        if(item.flip_x){const float old=u0;u0=1-u1;u1=1-old;}
                        if(item.flip_y){const float old=v0;v0=1-v1;v1=1-old;}
                        const SDL_FRect source{sample_x+u0*sample_width,sample_y+v0*sample_height,
                            (u1-u0)*sample_width,(v1-v0)*sample_height};
                        const SDL_FRect destination{origin+x0+dx+shift.x,y0+dy+shift.y,x1-x0,y1-y0};
                        if(pair){
                            const float cx=item.x+item.width*.5f,cy=item.y+item.height*.5f;
                            const auto pivot=camera?project(origin+cx,cy):SDL_FPoint{origin+cx+dx+shift.x,cy+dy+shift.y};
                            // Split masked runs at the padding between rounds.
                            // Compress the elongated art to a compact hot core.
                            for(int side:{-1,1}){
                                const float a=side<0?x0:std::max(cx,x0),b=side<0?std::min(cx,x1):x1;
                                if(b<=a)continue;
                                const float offset=.30f*side*item.width;
                                const float sx=.30f,sy=.55f;
                                const SDL_FRect dst{pivot.x+offset*wing_axis.x+(a-cx-offset)*sx,
                                    pivot.y+offset*wing_axis.y+(y0-cy)*sy,(b-a)*sx,(y1-y0)*sy};
                                const SDL_FRect src{source.x+(item.flip_x?x1-b:a-x0)*sample_width/item.width,
                                    source.y,(b-a)*sample_width/item.width,source.h};
                                if(camera)modulate(texture,reflections,reflected,color,item.opacity);
                                if(!render_orientation(texture,reflections,src,dst,reflected))throw std::runtime_error(SDL_GetError());
                            }
                        }else if(camera) {
                            const float u_left=(sample_x+(item.flip_x?u1:u0)*sample_width)/texture_width;
                            const float u_right=(sample_x+(item.flip_x?u0:u1)*sample_width)/texture_width;
                            const float v_top=(sample_y+(item.flip_y?v1:v0)*sample_height)/texture_height;
                            const float v_bottom=(sample_y+(item.flip_y?v0:v1)*sample_height)/texture_height;
                            const float alpha=item.opacity/255.0f;
                            const SDL_FColor tint{((color>>16)&255)/255.f*alpha,((color>>8)&255)/255.f*alpha,
                                (color&255)/255.f*alpha,alpha};
                            const SDL_Vertex vertices[]{
                                {project(origin+x0,y0),tint,{u_left,v_top}},
                                {project(origin+x1,y0),tint,{u_right,v_top}},
                                {project(origin+x0,y1),tint,{u_left,v_bottom}},
                                {project(origin+x1,y1),tint,{u_right,v_bottom}}
                            };
                            constexpr int triangles[]{0,1,2,1,3,2};
                            if(!SDL_RenderGeometry(renderer,texture,vertices,4,triangles,6))throw std::runtime_error(SDL_GetError());
                        } else if(!render_orientation(texture,reflections,source,destination,reflected))
                            throw std::runtime_error(SDL_GetError());
                    }
                    column=end;
                }
                row=row_end;
            }
        }
    }
public:
    std::optional<Presentation::FlightAnchors> flight_anchors(const Presentation::PlayerAircraftDraw& draw) const {
        const auto pose=std::find_if(pack_poses.begin(),pack_poses.end(),[&](const auto& item){return item.root_frame_address==draw.root_frame_address;});
        if(pose==pack_poses.end() || !pose->align_exhaust)return {};
        const auto sample=sampling_rect(*pose,draw);
        const auto project=[&](float x,float y){return Presentation::ExhaustPoint{
            draw.x+(draw.flip_x?1-x:x)*draw.width,draw.y+(draw.flip_y?1-y:y)*draw.height};};
        Presentation::FlightAnchors result{};
        for(const auto& nozzle:pose->nozzles){
            const float x=(nozzle.art.x-sample.x)/sample.w,y=(nozzle.art.y-sample.y)/sample.h;
            if(nozzle.name=="left" || nozzle.name=="right"){
                if(x<0 || x>1 || y<0 || y>1)return {};
                result.engines[nozzle.name=="right"]={project(nozzle.native.x/pose->base_width,nozzle.native.y/pose->base_height),project(x,y)};
            }else if(nozzle.name=="wing-left" || nozzle.name=="wing-right")
                result.wings[nozzle.name=="wing-right"]=project(x,y);
            else if(nozzle.name=="forward")result.forward=project(x,y);
        }
        return result;
    }
    std::optional<Presentation::AircraftExhaust> exhaust(const Presentation::PlayerAircraftDraw& draw) const {
        if(auto anchors=flight_anchors(draw)){
            if(anchors->forward){
                // Both engine axes are parallel. Derive the projected length
                // from the airframe, independent of each ROM cel's aspect.
                const auto a=anchors->engines[0].art,b=anchors->engines[1].art;
                const float x=(a.x+b.x)*.5f-anchors->forward->x,y=(a.y+b.y)*.5f-anchors->forward->y;
                const float span=std::hypot(b.x-a.x,b.y-a.y),distance=std::hypot(x,y);
                if(span>0 && distance>.01f){
                    const float scale=(span*.75f+std::min(distance,span*1.5f)*.76f)/distance;
                    for(auto& engine:anchors->engines)engine.jet={x*scale,y*scale};
                }
            }
            return anchors->engines;
        }
        return {};
    }
    explicit NativePlayerAircraft(SDL_Renderer* renderer):renderer(renderer),
        software_renderer(SDL_GetRendererName(renderer) && std::string_view(SDL_GetRendererName(renderer))=="software"){}
    size_t mirror_bytes()const{return mirrored_pixels*4;}
    bool available()const{return bool(texture) || !pack_textures.empty();}
    const std::string& load_error()const{return error;}
    std::span<const unsigned> supported_roots()const{return roots;}
    // Use the existing ownership masks and native orientation flags. Keep
    // stage uploads separate from the reusable global pack cache.
    std::vector<unsigned> stage_art(const CustomStage::StagePackage* pack) {
        stage_textures.clear();
        std::vector<unsigned> installed;
        if(!pack)return installed;
        size_t budget=8*1024*1024;
        const auto upload=[&](const CustomStage::DecodedImage& image)->std::shared_ptr<Upload>{
            const size_t pixels=size_t(image.width)*image.height;
            if(pixels>budget)return {};
            budget-=pixels;
            Surface rgba(SDL_CreateSurface(image.width,image.height,SDL_PIXELFORMAT_RGBA32));
            if(!rgba || !SDL_PremultiplyAlpha(image.width,image.height,SDL_PIXELFORMAT_RGBA32,
                image.rgba.data(),image.width*4,SDL_PIXELFORMAT_RGBA32,rgba->pixels,rgba->pitch,false))return {};
            Texture next(SDL_CreateTextureFromSurface(renderer,rgba.get()));
            if(!next || !SDL_SetTextureBlendMode(next.get(),SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
                !SDL_SetTextureScaleMode(next.get(),SDL_SCALEMODE_LINEAR))return {};
            return std::make_shared<Upload>(Upload{std::move(next),make_reflections(std::move(rgba))});
        };
        for(const auto& sprite:pack->definition.sprites){
            if(!sprite.image || std::find(roots.begin(),roots.end(),sprite.frame)==roots.end())continue;
            auto base=upload(*sprite.image);
            if(!base)continue;
            stage_textures[sprite.frame]={base,sprite.stretch};
            installed.push_back(sprite.frame);
            if(sprite.frame!=0x11530)continue;
            const auto mild=pack->image(pack->pose_path(sprite.asset,"1"));
            const auto steep=pack->image(pack->pose_path(sprite.asset,"2"));
            if(!mild || !steep)continue;
            auto mid=upload(*mild),high=upload(*steep);
            if(!mid || !high)continue;
            // Seven banks, five pitch records each in the enemy-jet pack.
            // The final bank has a gap before its last three pitch records.
            constexpr unsigned first[]={0x11490,0x11620,0x117b0,0x11940,0x11ad0,0x11c60,0x11df0};
            for(unsigned bank=0;bank<7;++bank)for(unsigned pitch=0;pitch<5;++pitch){
                const unsigned root=first[bank]+pitch*0x50+(bank==6 && pitch>=2 ? 0x80 : 0);
                stage_textures.try_emplace(root,StageTexture{bank==0 ? base : bank==1 ? mid : high,false});
            }
        }
        return installed;
    }
    std::span<const Presentation::SpriteArtSelection> supported_art()const{return art_selections;}
    std::span<const AircraftPose> poses()const{return pack_poses;}
    std::span<const AircraftPose> registrations()const{return pack_poses;}

    // Stage every image and metadata record before replacing an accepted pack
    // or legacy image. Failed reloads leave both its pixels and supported roots.
    bool load_pack(const std::filesystem::path& path,const Presentation::EnemyAircraftAssets* enemies=nullptr) {
        return load_packs({&path,1},enemies);
    }
    bool load_packs(std::span<const std::filesystem::path> paths,const Presentation::EnemyAircraftAssets* enemies,
            std::span<const std::filesystem::path> damage_paths={},const NativePlayerAircraft* reuse=nullptr) {
        if(reuse && (reuse->renderer!=renderer || !enemies))reuse=nullptr;
        error.clear();
        try {
            std::vector<AircraftPose> descriptions;
            std::vector<std::shared_ptr<Upload>> next_textures;
            std::vector<Source> next_sources;
            std::vector<unsigned> next_roots;
            std::vector<Presentation::SpriteArtSelection> next_art;
            // Limit source pixels independently of the mirror cache. Allow all seven bundled
            // enemy families plus the other scene packs. The player damage pack
            // has its own allowance for individually authored distance cels.
            std::array<size_t,2> total_pixels{};
            for(size_t i=0;i<paths.size()+damage_paths.size();++i) {
                const bool damage=i>=paths.size();
                const auto& path=damage?damage_paths[i-paths.size()]:paths[i];
                const size_t pixel_budget=(damage?20u:96u)*1024*1024;
                const size_t first=descriptions.size(),before=total_pixels[damage];
                const Source* cached=nullptr;
                if(reuse)for(const auto& source:reuse->sources)
                    if(source.path==path && source.damage==damage){cached=&source;break;}
                std::vector<AircraftPose> poses;
                if(cached){
                    total_pixels[damage]+=cached->pixels;
                    if(total_pixels[damage]>pixel_budget)throw std::invalid_argument("Aircraft pack exceeds renderer texture pixel budget");
                    const auto start=reuse->pack_poses.begin()+cached->first;
                    poses.assign(start,start+cached->count);
                }else poses=AircraftPack::read(path);
                for(auto& pose:poses) {
                    if(pose.palette && !enemies)
                        throw std::invalid_argument("Sprite palette restrictions require a scene pack");
                    Presentation::SpriteArtSelection selection{pose.root_frame_address,pose.palette};
                    selection.player_damage=damage;
                    for(const auto& nozzle:pose.nozzles){
                        if(nozzle.name=="plume-1" || nozzle.name=="plume-2"){
                            selection.plume_phase=nozzle.name.back()-'0';
                            prepare_plume(selection.plume_phase);
                        }else if(nozzle.name!="flame")continue;
                        selection.attachment=std::array<float,2>{nozzle.native.x/pose.base_width,nozzle.native.y/pose.base_height};
                    }
                    if(std::any_of(next_art.begin(),next_art.end(),[&](const auto& prior){
                        return prior.player_damage==damage && prior.root==selection.root &&
                            (!prior.palette || !selection.palette || prior.palette==selection.palette);
                    }))throw std::invalid_argument("Sprite packs share a pose root and palette");
                    if((damage && (!enemies || !pose.lods.empty())) ||
                        (enemies && (!enemies->contains(pose.root_frame_address,pose.root_frame_address,
                            pose.base_width,pose.base_height,damage,pose.palette) ||
                            std::any_of(pose.lods.begin(),pose.lods.end(),[&](const auto& lod){
                                return !enemies->contains(pose.root_frame_address,lod.frame_address);
                            }))))
                        throw std::invalid_argument("Scene sprite pose or LOD does not match a supported ROM family");
                    next_art.push_back(selection);
                    if(std::find(next_roots.begin(),next_roots.end(),selection.root)==next_roots.end())
                        next_roots.push_back(selection.root);
                    if(cached){
                        next_textures.push_back(reuse->pack_textures[cached->first+descriptions.size()-first]);
                        descriptions.push_back(std::move(pose));
                        continue;
                    }
                    const auto image_path=AircraftPack::image_file(path,pose.image_path);Surface loaded;
#if SDL_VERSION_ATLEAST(3,4,0)
                    loaded.reset(SDL_LoadPNG(image_path.string().c_str()));
#endif
                    if(!loaded)loaded.reset(SDL_LoadBMP(image_path.string().c_str()));
                    if(!loaded)throw std::invalid_argument("Cannot load aircraft image "+pose.image_path.string()+": "+SDL_GetError());
                    if(loaded->w<1 || loaded->h<1 || loaded->w>4096 || loaded->h>4096)
                        throw std::invalid_argument("Aircraft pack images must be at most 4096x4096");
                    total_pixels[damage]+=size_t(loaded->w)*loaded->h;
                    if(total_pixels[damage]>pixel_budget)throw std::invalid_argument("Aircraft pack exceeds renderer texture pixel budget");
                    if(pose.source.x+pose.source.w>loaded->w || pose.source.y+pose.source.h>loaded->h)
                        throw std::invalid_argument("Aircraft source rectangle is outside its image");
                    Surface rgba(SDL_ConvertSurface(loaded.get(),SDL_PIXELFORMAT_RGBA32));
                    if(!rgba)throw std::runtime_error(SDL_GetError());
                    bool nonempty=false,transparent=false;
                    for(int y=0;y<rgba->h;++y) {
                        auto* row=static_cast<uint8_t*>(rgba->pixels)+y*rgba->pitch;
                        for(int x=0;x<rgba->w;++x) {
                            auto* pixel=row+x*4;const unsigned alpha=pixel[3];
                            transparent|=alpha==0;
                            if(x+1>pose.source.x && x<pose.source.x+pose.source.w && y+1>pose.source.y && y<pose.source.y+pose.source.h) {
                                nonempty|=alpha!=0;
                            }
                            for(unsigned c=0;c<3;++c)pixel[c]=uint8_t((unsigned(pixel[c])*alpha+127u)/255u);
                        }
                    }
                    const bool blank=enemies && !damage && enemies->blank(pose.root_frame_address);
                    if(blank ? nonempty : (!nonempty || !transparent))
                        throw std::invalid_argument(blank?"Blank arcade frame requires transparent art":
                            "Aircraft source requires a nonempty silhouette and transparent background");
                    Texture next(SDL_CreateTextureFromSurface(renderer,rgba.get()));
                    if(!next || !SDL_SetTextureBlendMode(next.get(),SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
                       !SDL_SetTextureScaleMode(next.get(),SDL_SCALEMODE_LINEAR))throw std::runtime_error(SDL_GetError());
                    next_textures.push_back(std::make_shared<Upload>(Upload{std::move(next),make_reflections(std::move(rgba))}));
                    descriptions.push_back(std::move(pose));
                }
                next_sources.push_back({path,damage,first,descriptions.size()-first,total_pixels[damage]-before});
            }
            mirrors.clear();mirrored_pixels=0;
            pack_poses=std::move(descriptions);pack_textures=std::move(next_textures);sources=std::move(next_sources);
            roots=std::move(next_roots);art_selections=std::move(next_art);texture.reset();texture_reflections={};
            return true;
        } catch(const std::exception& e) {error=e.what();return false;}
    }
    // Validate before replacing the previous accepted image. The alpha bounds
    // remove generator canvas padding without rewriting the authored PNG.
    bool load(const std::filesystem::path& path) {
        if(path.extension()==".aircraft")return load_pack(path);
        error.clear();Surface loaded;
#if SDL_VERSION_ATLEAST(3,4,0)
        loaded.reset(SDL_LoadPNG(path.string().c_str()));
#endif
        if(!loaded)loaded.reset(SDL_LoadBMP(path.string().c_str()));
        if(!loaded){error=SDL_GetError();return false;}
        if(loaded->w<120 || loaded->h<47 || loaded->w>4096 || loaded->h>4096){error="Aircraft art must be 120x47 or larger, at most 4096x4096";return false;}
        Surface rgba(SDL_ConvertSurface(loaded.get(),SDL_PIXELFORMAT_RGBA32));
        if(!rgba){error=SDL_GetError();return false;}
        int left=rgba->w,top=rgba->h,right=-1,bottom=-1;bool transparent=false;
        for(int y=0;y<rgba->h;++y){
            auto* row=static_cast<uint8_t*>(rgba->pixels)+y*rgba->pitch;
            for(int x=0;x<rgba->w;++x){auto* pixel=row+x*4;const unsigned alpha=pixel[3];
                transparent|=alpha==0;
                if(alpha){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}
                for(unsigned c=0;c<3;++c)pixel[c]=uint8_t((unsigned(pixel[c])*alpha+127)/255);
            }
        }
        if(right<left || !transparent){error="Aircraft art requires a nonempty silhouette and transparent background";return false;}
        Texture next(SDL_CreateTextureFromSurface(renderer,rgba.get()));
        if(!next || !SDL_SetTextureBlendMode(next.get(),SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
           !SDL_SetTextureScaleMode(next.get(),SDL_SCALEMODE_LINEAR)){error=SDL_GetError();return false;}
        Reflections next_reflections;std::vector<unsigned> next_roots;
        try {next_reflections=make_reflections(std::move(rgba));next_roots={0x100a0};}
        catch(const std::exception& e){error=e.what();return false;}
        extent={float(left),float(top),float(right-left+1),float(bottom-top+1)};
        mirrors.clear();mirrored_pixels=0;
        texture=std::move(next);texture_reflections=std::move(next_reflections);
        pack_poses.clear();pack_textures.clear();sources.clear();art_selections.clear();roots=std::move(next_roots);return true;
    }

    void draw(const Presentation::PlayerAircraftScene& scene,unsigned viewport_width,float dx=0,float dy=0,
            const CameraTransform* camera=nullptr,const SpriteMotion* motion=nullptr,SDL_FPoint wing_axis={1,0},float deck_offset=0) {
        if(!available())return;
        if(viewport_width<320 || viewport_width>640 || viewport_width%2)
            throw std::invalid_argument("Invalid aircraft viewport");
        if(software_renderer)read_raster_transform();
        if(!texture){draw_pack(scene,viewport_width,dx,dy,camera,motion,wing_axis,deck_offset);return;}
        const float origin=float(viewport_width-320)/2;
        for(const auto& item:scene.draws){
            if(!valid_scene_item(item,scene))
                throw std::invalid_argument("Invalid aircraft rectangle or ownership mask");
            const auto flip=SDL_FlipMode((item.flip_x?SDL_FLIP_HORIZONTAL:0)|(item.flip_y?SDL_FLIP_VERTICAL:0));
            modulate(texture.get(),texture_reflections,flip,item.tint,item.opacity);
            // Runs of native ownership cells clip HD sampling, retaining full
            // texture resolution inside each cell on high-DPI displays.
            const unsigned columns=item.mask_width?item.mask_width:320;
            const int mask_x=item.mask_width?item.mask_x:0;
            for(unsigned y=item.top;y<=item.bottom;++y)for(unsigned col=0;col<columns;){
                const auto row=item.mask_offset+(item.mask_width?y-item.top:y)*columns;
                if(!scene.visibility[row+col]){++col;continue;}
                unsigned end=col+1;
                while(end<columns && scene.visibility[row+end])++end;
                const int x=mask_x+int(col),right=mask_x+int(end);
                float u0=(float(x)-item.x)/item.width,u1=(float(right)-item.x)/item.width;
                float v0=(float(y)-item.y)/item.height,v1=(float(y+1)-item.y)/item.height;
                if(item.flip_x){const auto old=u0;u0=1-u1;u1=1-old;}
                if(item.flip_y){const auto old=v0;v0=1-v1;v1=1-old;}
                const SDL_FRect source{extent.x+u0*extent.w,extent.y+v0*extent.h,(u1-u0)*extent.w,(v1-v0)*extent.h};
                const SDL_FRect destination{origin+x+dx,float(y)+dy,float(end-col),1};
                if(!render_orientation(texture.get(),texture_reflections,source,destination,flip))throw std::runtime_error(SDL_GetError());
                col=end;
            }
        }
    }
};
}
