#include "AmpEngine.h"
#include "GuitarTuner.h"
#include "RoomBank.h"
#include <cmath>
#include <iostream>
#include <vector>
#include <algorithm>
#include <numeric>
#include <stdexcept>

void check(bool pass,const char* message) {
    if(!pass)throw std::runtime_error(message);
}
std::vector<float> signal(double rate,float level,int n,float hz=440.f) {
    std::vector<float> v(static_cast<std::size_t>(n));
    for(int i=0;i<n;++i)v[i]=level*std::sin(2.f*yodo::pi*hz*i/static_cast<float>(rate));
    return v;
}
void render(std::vector<float>& v,double rate,yodo::Controls c,int stride=127) {
    yodo::AmpEngine amp;amp.prepare(rate,c);
    for(std::size_t i=0;i<v.size();i+=stride) {
        float* p[]={v.data()+i};amp.process(p,1,1,static_cast<int>(std::min<std::size_t>(stride,v.size()-i)));
    }
}
float rms(const std::vector<float>& v) {
    double sum=0; for(std::size_t i=v.size()/2;i<v.size();++i)sum+=v[i]*v[i];
    return std::sqrt(sum/(v.size()-v.size()/2));
}
float harmonics(const std::vector<float>& v,double sr,int hz) {
    auto mag=[&](int h){
        double r=0,im=0;
        for(std::size_t i=v.size()/2;i<v.size();++i) {
            double a=2.*std::numbers::pi*hz*h*i/sr;r+=v[i]*std::cos(a);im+=v[i]*std::sin(a);
        }
        return std::hypot(r,im);
    };
    double sum=0;for(int h=2;h<=8;++h)sum+=std::pow(mag(h),2.);
    return static_cast<float>(std::sqrt(sum)/mag(1));
}
static void checkRooms() {
    yodo::RoomBank bank;
    for(double rate:{44100.,48000.,88200.,96000.,192000.}) {
        const auto dry=signal(rate,.25f,static_cast<int>(rate*.5),220.f);
        std::array<std::vector<float>,3> tails;
        for(int mode=1;mode<4;++mode) {
            yodo::RoomSettings s;s.selected=mode;
            auto& params=s.params[mode-1];
            const int mixIndex=yodo::roomCounts[mode-1]-1;
            auto l=dry,r=dry;
            params[mixIndex]=0.f;
            bank.prepare(rate,s);
            bank.process(l.data(),r.data(),static_cast<int>(l.size()),s);
            check(l==dry && r==dry,"Airwindows zero mix must be exact bypass");
            params[mixIndex]=1.f;
            const auto renderRoom=[&](int stride,bool mono) {
                std::vector<float> left(static_cast<size_t>(rate*2),0.f),right(left.size(),0.f);
                left[0]=.8f;right[0]=.8f;
                bank.prepare(rate,s);
                for(size_t i=0;i<left.size();i+=stride)
                    bank.process(left.data()+i,mono?nullptr:right.data()+i,
                        static_cast<int>(std::min<size_t>(stride,left.size()-i)),s);
                check(std::all_of(left.begin(),left.end(),[](float v){return std::isfinite(v)&&std::abs(v)<8.f;}),"Airwindows nonfinite or unstable");
                if(!mono) {
                    check(std::all_of(right.begin(),right.end(),[](float v){return std::isfinite(v)&&std::abs(v)<8.f;}),"Airwindows stereo unstable");
                    check(left!=right,"Airwindows stereo reflections missing");
                    for(size_t i=0;i<left.size();++i)left[i]=(left[i]+right[i])*.5f;
                }
                return left;
            };
            auto mono=renderRoom(193,true);
            auto stereo=renderRoom(257,false);
            check(mono==stereo,"Airwindows mono fold or block invariance");
            check(std::any_of(mono.begin()+static_cast<int>(rate*.01),mono.end(),
                [](float v){return std::abs(v)>1.e-6f;}),"Airwindows tail missing");
            tails[mode-1]=std::move(mono);
            // Parameter endpoints and automation at elevated signal level.
            bank.prepare(rate,s);
            auto audio=dry,second=dry;
            for(size_t i=0;i<audio.size();i+=193) {
                for(int j=0;j<mixIndex;++j)params[j]=((i/193+j)%3)*.5f;
                bank.process(audio.data()+i,second.data()+i,
                    static_cast<int>(std::min<size_t>(193,audio.size()-i)),s);
            }
            check(std::all_of(audio.begin(),audio.end(),[](float v){return std::isfinite(v)&&std::abs(v)<8.f;}),"Airwindows automation unstable");
            check(std::all_of(second.begin(),second.end(),[](float v){return std::isfinite(v)&&std::abs(v)<8.f;}),"Airwindows stereo automation unstable");
        }
        check(tails[0]!=tails[1] && tails[0]!=tails[2] && tails[1]!=tails[2],"Room algorithms not distinct");
        // Preserve the original stereo WoodenChest output when selected.
        yodo::RoomSettings s;s.woodMix=.08;s.woodReso=.5;s.woodSelect=4;
        auto a=dry,b=dry,ar=dry,br=dry;
        yodo::WoodenChest old{};old.prepare(rate,s.woodMix,s.woodReso);
        bank.prepare(rate,s);
        old.process(a.data(),ar.data(),static_cast<int>(a.size()),s.woodSelect,s.woodMix,s.woodReso);
        bank.process(b.data(),br.data(),static_cast<int>(b.size()),s);
        check(a==b&&ar==br,"WoodenChest legacy path changed");
        // Switching models on zero mix is an exact bypass after both fades.
        s.woodMix=0.;for(int m=0;m<3;++m)s.params[m][yodo::roomCounts[m]-1]=0.f;
        bank.prepare(rate,s);
        for(int mode:{1,3,2,0}) {
            s.selected=mode;b=dry;br=dry;
            bank.process(b.data(),br.data(),static_cast<int>(b.size()),s);
            check(b==dry&&br==dry,"Room selector switch at zero mix changed dry signal");
        }
    }
    std::cout<<"Airwindows room checks passed\n";
}

int main() try {
    checkRooms();
    // New dial gives the player a wider physical range for clean/edge,
    // without changing the existing drive circuit or its endpoints.
    check(std::abs(yodo::legacyGainFromDial(4.f)-1.5f)<1.e-5f,"new gain 4 anchor");
    check(std::abs(yodo::gainDialFromLegacy(1.5f)-4.f)<1.e-5f,"legacy gain 1.5 anchor");
    check(yodo::legacyGainFromDial(0.f)==0.f && yodo::legacyGainFromDial(10.f)==10.f,"gain endpoints");
    float lastGain=-1.f;
    for(int i=0;i<=100;++i) {
        const float dial=i*.1f;
        const float legacy=yodo::legacyGainFromDial(dial);
        check(legacy>lastGain,"gain taper not monotonic");
        if(dial>0.f && dial<10.f) check(legacy<dial,"gain not gentler");
        check(std::abs(yodo::gainDialFromLegacy(legacy)-dial)<3.e-5f,"gain taper round trip");
        lastGain=legacy;
    }
    const std::array<float,6> oldPresetGain{1.1f,2.4f,4.1f,4.3f,8.f,4.1f};
    for(size_t i=0;i<oldPresetGain.size();++i)
        check(std::abs(yodo::legacyGainFromDial(yodo::presets[i].controls.gain)-oldPresetGain[i])<1.e-5f,
              "factory gain changed");
    check(std::abs(yodo::legacyGainFromDial(yodo::Controls{}.gain)-2.4f)<1.e-5f,"default gain changed");
    // Compare the dry voicings at equal digital input, independent of output trims.
    auto probe=[](int preset,float db,int hz) {
        auto controls=yodo::presets[preset].controls;
        controls.cabinet=false; controls.reverb=0; controls.output=0;
        auto v=signal(48000.,yodo::dbGain(db),24000,hz);
        render(v,48000.,controls);
        return v;
    };
    float previous=0;
    for(int i=0;i<4;++i) {
        const float thd=harmonics(probe(i,-24,500),48000.,500);
        check(thd>previous && thd<.26f,"clean-to-edge progression");
        previous=thd;
    }
    auto growth=[&](int i) {
        return 20*std::log10(rms(probe(i,-12,500))/rms(probe(i,-36,500)));
    };
    check(growth(0)>21 && growth(1)>17 && growth(1)<21 && growth(2)<16,
          "clean headroom or edge compression changed");
    auto relative=[&](int i,int hz) {
        return rms(probe(i,-36,hz))/rms(probe(i,-36,500));
    };
    check(relative(1,4000)>4 && relative(1,4000)<6,"chime presence");
    check(relative(3,80)>1.7f*relative(2,80),"warm edge bass contrast");
    const float tightTHD=harmonics(probe(5,-24,500),48000.,500);
    check(tightTHD>.065f && tightTHD<.10f,"tight breakup threshold");
    check(growth(5)>10 && growth(5)<13,"tight dynamic range");
    check(relative(5,80)<.30f && relative(5,4000)<2.f,"tight frequency balance");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        yodo::WoodenChest chest{};
        for(int room=0;room<=16;++room) {
            auto dry=signal(rate,.15f,8192);
            auto run=[&](double mix,int stride) {
                auto left=dry,right=dry;
                chest.prepare(rate,mix,.5);
                for(int i=0;i<8192;i+=stride)
                    chest.process(left.data()+i,right.data()+i,std::min(stride,8192-i),room,mix,.5);
                return left;
            };
            check(run(0.,128)==dry,"WoodenChest bypass");
            auto wet=run(1.,8192),blend=run(.08,127);
            check(rms(wet)>.0001f && wet!=dry,"WoodenChest wet signal");
            for(size_t i=0;i<dry.size();++i)
                check(std::abs(blend[i]-(dry[i]*.92f+wet[i]*.08f))<1.e-6f,"WoodenChest mix");
            chest.process(dry.data(),nullptr,8192,(room+1)%17,1.,1.);
            check(std::all_of(dry.begin(),dry.end(),[](float v){return std::isfinite(v);}),"mono room switch");
        }
    }
    // Check cabinet placement for each model with a time-varying gate.
    for(bool spring:{false,true})
    for(bool after:{false,true})
    for(float level:{0.f,10.f}) {
        yodo::AmpEngine engine;
        yodo::Controls controls;
        controls.spring=spring;
        controls.reverbAfter=after;controls.reverb=level;controls.cabinet=true;
        engine.prepare(48000.,controls);
        std::vector<float> audio(24000,0.f);audio[0]=.8f;
        float* channels[]={audio.data()};
        int pos=0;float tail=0;
        engine.processWithCabinet(channels,1,1,24000,[&](float** x,int,int n,float* mix){
            for(int i=0;i<n;++i,++pos) {
                mix[i]=1.f;
                if(pos>8000) tail=std::max(tail,std::abs(x[0][i]));
                if(pos>=1024) x[0][i]=0.f;
            }
        });
        check(level>0 && !after?tail>1.e-5f:tail<1.e-6f,"reverb must feed the IR");
        check(after && level>0?rms(audio)>1.e-6f:rms(audio)<1.e-6f,"post-cabinet tail");
    }
    for(double sr:{44100.,48000.,96000.}) {
        yodo::Controls c;
        c.reverb=0;
        auto dry=signal(sr,.08f,24000),muted=dry;
        render(dry,sr,c);
        c.spring=true;
        render(muted,sr,c);
        check(dry==muted,"spring changed dry amp");
        c.reverb=5;
        auto spring=signal(sr,.08f,24000),split=spring,original=spring;
        render(spring,sr,c);
        render(split,sr,c,17);
        c.spring=false;
        render(original,sr,c);
        check(spring==split && spring!=original && spring!=dry,"spring model or block size");
        // Exercise both directions while a sustained note fills both tanks.
        yodo::AmpEngine engine;
        engine.prepare(sr,c);
        auto note=signal(sr,.05f,24000);
        for(int start:{0,8000,16000}) {
            c.spring=start==8000;
            engine.setControls(c);
            float* ptr[]={note.data()+start};
            engine.process(ptr,1,1,8000);
            check(std::all_of(ptr[0],ptr[0]+8000,[](float x){return std::isfinite(x);}),"reverb switch");
        }
    }
    // A unity external convolution makes exact level ratios testable without
    // file I/O. The trim must scale only the selected IR, before post reverb.
    for(bool after:{false,true}) {
        auto apply=[&](float db,bool cab,float irMix,bool ramp=false) {
            yodo::AmpEngine engine;
            yodo::Controls controls;
            controls.reverbAfter=after;controls.reverb=3.f;controls.cabinet=cab;
            controls.irLevel=ramp?0.f:db;
            engine.prepare(48000.,controls);
            auto audio=signal(48000.,.12f,48000);
            auto filter=[&](float** x,int count,int size,float* mix) {
                for(int i=0;i<size;++i) {
                    mix[i]=irMix;
                    for(int ch=0;ch<count;++ch)x[ch][i]*=.5f;
                }
            };
            float* pointers[]={audio.data()};
            engine.processWithCabinet(pointers,1,1,24000,filter);
            controls.irLevel=db;engine.setControls(controls);
            pointers[0]=audio.data()+24000;
            engine.processWithCabinet(pointers,1,1,24000,filter);
            return audio;
        };
        auto unity=apply(0,true,1),boost=apply(6,true,1),cut=apply(-18,true,1);
        for(size_t i=0;i<unity.size();++i) {
            check(std::abs(boost[i]-unity[i]*yodo::dbGain(6.f))<2.e-6f,"IR level boost");
            check(std::abs(cut[i]-unity[i]*yodo::dbGain(-18.f))<2.e-6f,"IR level cut");
        }
        check(apply(0,true,0)==apply(6,true,0),"IR level changes built-in cabinet");
        check(apply(0,false,1)==apply(6,false,1),"IR level changes bypassed cabinet");
        check(apply(99,true,1)==boost,"IR level exceeds +6 dB cap");
        auto ramp=apply(6,true,1,true);
        check(std::equal(ramp.begin(),ramp.begin()+24000,unity.begin()),"IR level ramp changes earlier audio");
        check(std::abs(ramp[24000]-unity[24000])<.001f,"IR level abrupt gain jump");
        for(size_t i=47000;i<ramp.size();++i)
            check(std::abs(ramp[i]-boost[i])<.001f,"IR level ramp did not settle");
    }
    for(int sr:{44100,48000,88200,96000,192000}) {
        yodo::GuitarTuner tuner;
        tuner.enabled=true;
        for(double base:{73.416,82.407,110.,146.832,195.998,246.942,329.628,440.,659.255,1318.51}) {
            for(double cents:{-20.,0.,17.}) {
                const double hz=base*std::exp2(cents/1200.);
                auto wave=signal(sr,.12f,sr/8,static_cast<float>(hz));
                auto harmonic=signal(sr,.08f,sr/8,static_cast<float>(2*hz));
                for(size_t i=0;i<wave.size();++i) wave[i]+=harmonic[i];
                tuner.prepare(sr);
                tuner.capture(wave.data(),nullptr,static_cast<int>(wave.size()));
                const double measured=tuner.frequency();
                if(!(std::abs(1200.*std::log2(measured/hz))<5.)) {
                    std::cerr<<sr<<" Hz: expected "<<hz<<" measured "<<measured<<'\n';
                    check(false,"tuner pitch");
                }
            }
        }
        auto zero=signal(sr,0.f,sr/8);
        tuner.capture(zero.data(),nullptr,sr/8);
        check(tuner.frequency()==0.,"tuner silence");
        auto right=signal(sr,.2f,sr/8,110.f);
        tuner.capture(zero.data(),right.data(),sr/8);
        check(std::abs(tuner.frequency()-110.)<.2,"right input tuner");
    }
    yodo::Oversampler os;os.reset();
    std::array<float,80> impulse{};
    for(std::size_t i=0;i<impulse.size();++i)impulse[i]=os.tick(i==0?1.f:0.f,[](float x){return x;});
    check(std::distance(impulse.begin(),std::max_element(impulse.begin(),impulse.end()))==yodo::AmpEngine::latencySamples,"oversampling latency");
    check(std::abs(std::accumulate(impulse.begin(),impulse.end(),0.f)-1.f)<.001f,"oversampling unity DC gain");
    for(double rate:{44100.,48000.,88200.,96000.}) {
        int n=static_cast<int>(rate*.5);
        auto clean=yodo::presets[0].controls;clean.reverb=0;clean.output=0;
        auto edge=yodo::presets[2].controls;edge.reverb=0;edge.output=0;
        auto crunch=yodo::presets[4].controls;crunch.reverb=0;crunch.output=0;
        auto a=signal(rate,.15f,n),b=a,c=a,d=a;
        render(a,rate,clean);render(b,rate,edge);render(c,rate,crunch);render(d,rate,clean,17);
        check(a==d,"block-size-dependent DSP");
        check(std::all_of(a.begin(),a.end(),[](float x){return std::isfinite(x);}),"nonfinite output");
        float cleanTHD=harmonics(a,rate,440),edgeTHD=harmonics(b,rate,440),crunchTHD=harmonics(c,rate,440);
        std::cout<<rate<<" Hz: clean THD="<<cleanTHD<<", edge="<<edgeTHD<<", crunch="<<crunchTHD<<'\n';
        check(rms(a)>.015f,"clean tone too quiet");
        check(cleanTHD<.06f,"clean not sufficiently clean");
        check(edgeTHD>cleanTHD*1.25f && crunchTHD>edgeTHD*1.3f,"gain does not increase harmonics");
        auto low=clean,high=clean;low.treble=0;high.treble=10;
        auto l=signal(rate,.04f,n,2700),h=l;render(l,rate,low);render(h,rate,high);
        check(rms(h)>rms(l)*1.5f,"treble control ineffective");
        low=clean;high=clean;low.bass=0;high.bass=10;
        l=signal(rate,.04f,n,100);h=l;render(l,rate,low);render(h,rate,high);
        check(rms(h)>rms(l)*1.5f,"bass control ineffective");
        auto noCab=clean;noCab.cabinet=false;
        l=signal(rate,.04f,n,9000);h=l;render(l,rate,clean);render(h,rate,noCab);
        check(rms(h)>rms(l)*5.f,"cabinet filter ineffective");
        std::vector<float> silence(static_cast<std::size_t>(n),0.f);render(silence,rate,clean);
        check(rms(silence)<1.e-6f,"unexpected noise in silence");
        auto wet=clean;wet.reverb=10;
        std::vector<float> tail(static_cast<std::size_t>(n),0.f);tail[0]=.8f;render(tail,rate,wet);
        check(rms(tail)>1.e-6f,"reverb tail missing");
        auto lch=signal(rate,.2f,n),rch=lch;
        yodo::AmpEngine stereo;stereo.prepare(rate,clean);float* ptrs[]={lch.data(),rch.data()};
        stereo.process(ptrs,2,2,n);
        check(lch==rch,"unexpected stereo crosstalk");
        // Exercise frame-by-frame smoothing, extreme parameters and mono to stereo.
        auto extreme=crunch;extreme.input=18;extreme.output=6;extreme.master=10;extreme.gain=10;extreme.reverb=10;
        stereo.setControls(extreme);stereo.process(ptrs,2,1,n);
        check(std::all_of(rch.begin(),rch.end(),[](float x){return std::isfinite(x)&&std::abs(x)<8.f;}),"extreme settings unstable");
    }
    std::cout<<"DSP checks passed\n";return 0;
} catch(const std::exception& e) {std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}

