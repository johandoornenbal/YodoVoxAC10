#pragma once
#include "WoodenChest.h"
#include "airwindows/kWoodRoom.h"
#include "airwindows/kRockstar2.h"
#include "airwindows/kGuitarHall2.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <memory>

namespace yodo {
inline constexpr std::array roomNames{"WoodenChest","kWoodRoom","kRockstar2","kGuitarHall2"};
struct RoomParameter { const char* id; const char* label; float initial; };
inline constexpr std::array<int,3> roomCounts{6,5,6};
inline constexpr std::array<std::array<RoomParameter,6>,3> roomParameters{{
    {{{"woodRoomRegen","Regen",50.f},{"woodRoomDerez","Derez",50.f},{"woodRoomFilter","Filter",25.f},
      {"woodRoomEarly","Early RF",50.f},{"woodRoomPosition","Position",75.f},{"woodRoomMix","Mix",15.f}}},
    {{{"rockstarRegen","Regen",50.f},{"rockstarPosition","Position",75.f},{"rockstarDownRez","DownRez",100.f},
      {"rockstarDistance","Distance",25.f},{"rockstarMix","Mix",15.f},{nullptr,nullptr,0.f}}},
    {{{"guitarHallRegen","Regen",50.f},{"guitarHallDerez","Derez",50.f},{"guitarHallFilter","Filter",50.f},
      {"guitarHallEarly","Early RF",50.f},{"guitarHallPosition","Position",50.f},{"guitarHallMix","Mix",15.f}}}
}};
struct RoomSettings {
    int selected=0, woodSelect=0;
    double woodMix=0., woodReso=.5;
    std::array<std::array<float,6>,3> params{};
    RoomSettings() {
        for(int m=0;m<3;++m) for(int i=0;i<roomCounts[m];++i)
            params[m][i]=roomParameters[m][i].initial/100.f;
    }
};

// All delay storage is allocated before audio processing. Only the selected
// network runs. Switch through dry with a short fade instead of abruptly
// cutting the old tail or replaying stale memory when returning to a model.
class RoomBank {
    struct Models {
        WoodenChest chest{};
        airwindows::kwoodroom::Model wood{};
        airwindows::krockstar2::Model rock{};
        airwindows::kguitarhall2::Model hall{};
    };
    std::unique_ptr<Models> models=std::make_unique<Models>();
    double rate=44100.;
    float fade=1.f, wet=0.f, step=1.f;
    int mode=0;
    bool prepared=false;
    template<class T> static T unit(T x) noexcept {return std::isfinite(x)?std::clamp(x,T(0),T(1)):T(0);}
    static float toward(float x,float dest,float inc) noexcept {
        return x<dest?std::min(dest,x+inc):std::max(dest,x-inc);
    }
    void resetMode(int next,const RoomSettings& s) noexcept {
        mode=next;
        switch(mode) {
            case 0: models->chest.prepare(rate,unit(s.woodMix),unit(s.woodReso));break;
            case 1: models->wood.reset(rate);break;
            case 2: models->rock.reset(rate);break;
            case 3: models->hall.reset(rate);break;
        }
        if(mode) wet=unit(s.params[mode-1][roomCounts[mode-1]-1]);
    }
public:
    void prepare(double sr,const RoomSettings& s) noexcept {
        rate=std::max(8000.,sr);
        step=static_cast<float>(1./(.020*rate));
        fade=1.f;
        resetMode(std::clamp(s.selected,0,3),s);
        prepared=true;
    }
    void process(float* left,float* right,int n,const RoomSettings& s) noexcept {
        if(!prepared || n<=0)return;
        const int target=std::clamp(s.selected,0,3);
        // Keep the original WoodenChest path unchanged during normal playback.
        if(mode==0 && target==0 && fade==1.f) {
            models->chest.process(left,right,n,std::clamp(s.woodSelect,0,16),unit(s.woodMix),unit(s.woodReso));
            return;
        }
        constexpr int chunk=128;
        std::array<float,chunk> l{},r{};
        for(int offset=0;offset<n;) {
            const int count=std::min(chunk,n-offset);
            const bool changing=target!=mode;
            for(int i=0;i<count;++i) {
                l[i]=left[offset+i];
                r[i]=right?right[offset+i]:l[i];
            }
            float targetWet=1.f;
            if(mode==0) {
                models->chest.process(l.data(),right?r.data():nullptr,count,
                    std::clamp(s.woodSelect,0,16),unit(s.woodMix),unit(s.woodReso));
            } else {
                auto p=s.params[mode-1];
                for(auto& x:p)x=unit(x);
                targetWet=p[roomCounts[mode-1]-1];
                float* chans[]{l.data(),r.data()};
                switch(mode) {
                    case 1: models->wood.setParameters(p);models->wood.process(chans,chans,count);break;
                    case 2: models->rock.setParameters(p);models->rock.process(chans,chans,count);break;
                    case 3: models->hall.setParameters(p);models->hall.process(chans,chans,count);break;
                }
            }
            for(int i=0;i<count;++i) {
                fade=toward(fade,changing?0.f:1.f,step);
                if(mode)wet=toward(wet,targetWet,step);
                const float mix=fade*(mode?wet:1.f);
                if(mix==0.f)continue;
                const float wl=(!right && mode)?(l[i]+r[i])*.5f:l[i];
                auto& dl=left[offset+i];
                dl=mix==1.f?wl:dl+(wl-dl)*mix;
                if(right) {
                    auto& dr=right[offset+i];
                    dr=mix==1.f?r[i]:dr+(r[i]-dr)*mix;
                }
            }
            offset+=count;
            if(changing && fade==0.f)resetMode(target,s);
        }
    }
};
} // namespace yodo
