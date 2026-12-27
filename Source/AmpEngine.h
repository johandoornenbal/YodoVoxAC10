#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace yodo {
constexpr float pi = std::numbers::pi_v<float>;
inline float dbGain(float db) noexcept { return std::pow(10.f, db / 20.f); }
inline float finite(float x) noexcept { return std::isfinite(x) ? x : 0.f; }
inline float pole(float hz, double rate) noexcept { return 1.f - std::exp(-2.f * pi * hz / static_cast<float>(rate)); }

// Gain dial v0.10: allocate more travel to clean and edge-of-breakup.
// (0.4 ^ 2.0704345) = 0.15, so new 4.0 reproduces the old 1.5.
inline constexpr float gainTaperExponent=2.070434545f;
inline constexpr float defaultGain=5.0193558f; // old 2.4 (Chime)
inline float legacyGainFromDial(float dial) noexcept {
    return 10.f*std::pow(std::clamp(dial,0.f,10.f)*.1f,gainTaperExponent);
}
inline float gainDialFromLegacy(float legacy) noexcept {
    return 10.f*std::pow(std::clamp(legacy,0.f,10.f)*.1f,1.f/gainTaperExponent);
}

struct Controls {
    float input = 0.f;       // dB before the amplifier
    float gain = defaultGain; // 0..10, v0.10 dial scale
    float bass = 4.5f;
    float treble = 5.5f;
    float master = 4.5f;    // output-stage drive, not DAW output
    float reverb = 1.5f;
    float output = -6.f;    // independent post-amp dB
    bool cabinet = true;
    bool tight = false;
    bool reverbAfter = false;
    float irLevel = 0.f;    // dB, loaded cabinet IR only
    bool spring = false;
};

struct Preset { const char* name; Controls controls; };
inline const std::array<Preset, 6> presets {{
    {"Glassy clean", {0.f, gainDialFromLegacy(1.1f), 4.6f, 5.7f, 4.0f, 1.7f, -2.f, true}},
    {"Chime",        {0.f, gainDialFromLegacy(2.4f), 4.5f, 5.5f, 4.5f, 1.5f, -6.f, true}},
    {"Just breaking",{0.f, gainDialFromLegacy(4.1f), 4.2f, 5.4f, 5.5f, 1.2f, -10.f, true}},
    {"Warm edge",    {0.f, gainDialFromLegacy(4.3f), 8.5f, 5.4f, 4.1f, 0.9f, -10.f, true}},
    {"British crunch",{0.f, gainDialFromLegacy(8.0f), 3.7f, 5.2f, 6.6f, 0.7f, -12.f, true}},
    {"Tight edge",   {0.f, gainDialFromLegacy(4.1f), 5.f, 5.f, 5.5f, 0.8f, -11.f, true, true}}
}};

struct Smoother {
    float v{}, target{}, a{};
    void reset(float val, double sr, float ms=18.f) { v = target = val; a = pole(1000.f / (2.f*pi*ms), sr); }
    float tick() noexcept { return v += a * (target - v); }
};

struct OnePole {
    float z{}, a{};
    void init(float hz, double sr) { z = 0.f; a = pole(hz,sr); }
    float low(float x) noexcept { z += a*(x-z); return z; }
    float high(float x) noexcept { return x-low(x); }
};

struct Biquad {
    float b0=1.f,b1{},b2{},a1{},a2{},z1{},z2{};
    void set(float nb0,float nb1,float nb2,float na0,float na1,float na2) {
        b0=nb0/na0; b1=nb1/na0; b2=nb2/na0; a1=na1/na0; a2=na2/na0; z1=z2=0.f;
    }
    void highpass(float hz,float q,double sr) {
        float w=2.f*pi*hz/static_cast<float>(sr), c=std::cos(w), a=std::sin(w)/(2.f*q);
        set((1+c)*.5f,-1-c,(1+c)*.5f,1+a,-2*c,1-a);
    }
    void lowpass(float hz,float q,double sr) {
        float w=2.f*pi*hz/static_cast<float>(sr), c=std::cos(w), a=std::sin(w)/(2.f*q);
        set((1-c)*.5f, 1-c,(1-c)*.5f,1+a,-2*c,1-a);
    }
    void peak(float hz,float q,float db,double sr) {
        float w=2.f*pi*hz/static_cast<float>(sr), c=std::cos(w), s=std::sin(w)/(2.f*q), a=dbGain(db*.5f);
        set(1+s*a,-2*c,1-s*a,1+s/a,-2*c,1-s/a);
    }
    float tick(float x) noexcept {
        float y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y;
    }
};

// Fixed 4x linear-phase interpolation/decimation. Two 65-tap filters have
// 32 high-rate samples of delay each = 16 host samples overall.
class Oversampler {
    static constexpr int taps=65;
    std::array<float,taps> h{}, down{};
    std::array<float,17> up{};
    int iu=0, id=0;
public:
    static constexpr int latency=16;
    void reset() {
        up.fill(0);down.fill(0);iu=id=0;
        float sum=0;
        for(int i=0;i<taps;++i) {
            float n=static_cast<float>(i-32), fc=.1125f;
            float sinc=n==0.f?2.f*fc:std::sin(2.f*pi*fc*n)/(pi*n);
            float window=.42f-.5f*std::cos(2.f*pi*i/64.f)+.08f*std::cos(4.f*pi*i/64.f);
            h[static_cast<std::size_t>(i)]=sinc*window;sum+=sinc*window;
        }
        for(auto& c:h)c/=sum;
    }
    template<class Process> float tick(float x,Process&& process) noexcept {
        iu=(iu+1)%17;up[static_cast<std::size_t>(iu)]=x;
        float output=0.f;
        for(int phase=0;phase<4;++phase) {
            float y=0.f;
            for(int k=phase,j=0;k<taps;k+=4,++j)
                y+=4.f*h[static_cast<std::size_t>(k)]*up[static_cast<std::size_t>((iu-j+17)%17)];
            id=(id+1)%taps; down[static_cast<std::size_t>(id)]=process(y);
            // Decimate at phase zero so the group delay is an integer 16.
            if(phase==0)
                for(int k=0;k<taps;++k)
                    output+=h[static_cast<std::size_t>(k)]*down[static_cast<std::size_t>((id-k+taps)%taps)];
        }
        return output;
    }
};

struct Delay {
    std::vector<float> data;
    std::size_t pos{};
    float lp{};
    void prepare(double sr,float ms) { data.assign(std::max<std::size_t>(1, static_cast<std::size_t>(sr*ms*.001)),0.f); pos=0;lp=0; }
    float comb(float x,float feedback,float damp) noexcept {
        float y=data[pos];lp+=damp*(y-lp);data[pos]=x+feedback*lp;advance();return y;
    }
    float allpass(float x) noexcept {
        float y=data[pos]; float out=y-.55f*x;data[pos]=x+.55f*out;advance();return out;
    }
    void advance() noexcept { if(++pos==data.size())pos=0; }
};

class Room {
    std::array<Delay,4> combs;
    std::array<Delay,2> diff;
    OnePole low, high;
    float damp=.3f;
public:
    void prepare(double sr,int channel) {
        constexpr std::array<float,4> times{29.7f,37.1f,41.1f,43.7f};
        for(std::size_t i=0;i<combs.size();++i)combs[i].prepare(sr,times[i]+channel*1.3f);
        diff[0].prepare(sr,5.1f+channel*.6f);diff[1].prepare(sr,1.7f+channel*.3f);
        low.init(160.f,sr);high.init(4200.f,sr);damp=pole(3100.f,sr);
    }
    float tick(float x) noexcept {
        float y=0.f;
        x=high.low(low.high(x));
        for(auto& c:combs)y+=c.comb(x,.76f,damp);
        y*=.25f;
        for(auto& d:diff)y=d.allpass(y);
        return y;
    }
};

// Ported from YodoPrinceton bcf9ba8. The original room uses a different allpass.
struct SpringDelay {
    std::vector<float> data;
    std::size_t pos{};
    float lp{};
    void prepare(double sr,float ms) { data.assign(std::max<std::size_t>(1, static_cast<std::size_t>(sr*ms*.001)),0.f); pos=0;lp=0; }
    float allpass(float x) noexcept {
        const float out=data[pos]+.57f*x;
        data[pos]=x-.57f*out;
        advance();
        return out;
    }
    void advance() noexcept { if(++pos==data.size())pos=0; }
};

// Type 4 long tank. The pickup sees a one-way transit first, then
// successive round trips. Stretched allpasses delay the upper partials
// most strongly near the spring's dispersive cutoff.
class SpringTank {
    struct Path {
        SpringDelay travel;
        std::array<SpringDelay,36> sections;
        std::array<SpringDelay,4> scattering;
        float gain{},loss{},reflection{};
        void prepare(double sr,float ms,float cutoff,float seconds) {
            travel.prepare(sr,ms);
            for(size_t i=0;i<sections.size();++i) {
                const float spread=1.f+.035f*(static_cast<float>(i%7)-3.f);
                sections[i].prepare(sr,500.f*spread/cutoff+500.f/static_cast<float>(sr));
            }
            // Small reflections at the spring joins build density on
            // later passes while retaining the distinct first chirp.
            constexpr float times[]{.83f,1.63f,2.77f,4.31f};
            for(size_t i=0;i<scattering.size();++i)
                scattering[i].prepare(sr,times[i]*ms/72.f);
            gain=std::pow(.001f,(ms+11.f)/(1000.f*seconds));
            loss=pole(5700.f,sr);
            reflection=0;
        }
        float tick(float send) noexcept {
            float y=travel.data[travel.pos];
            // Tap the two-way delay at half length for the first arrival.
            float pickup=travel.data[(travel.pos+travel.data.size()/2)%travel.data.size()];
            travel.lp+=loss*(y-travel.lp);
            reflection=gain*travel.lp;
            for(auto& d:scattering)reflection=d.allpass(reflection);
            for(auto& d:sections)send=d.allpass(send);
            travel.data[travel.pos]=send;
            travel.advance();
            return pickup;
        }
    };
    Path a,b;
    Biquad driver, pickup, band;
    OnePole rumble;
public:
    void prepare(double sr,int channel) {
        a.prepare(sr,64.f+.45f*channel,4100.f,3.55f);
        b.prepare(sr,80.f-.55f*channel,3650.f,3.15f);
        driver.highpass(285.f,.68f,sr);
        band.peak(2150.f,.85f,3.5f,sr);
        pickup.lowpass(4850.f,.65f,sr);
        rumble.init(165.f,sr);
    }
    float tick(float x) noexcept {
        // Weak energy-preserving coupling at the anchors, with polarity
        // reversal on reflection. Capture both states before advancing.
        const float u=a.reflection,v=b.reflection;
        const float send=driver.tick(x);
        const float left=a.tick(send-.96f*u+.28f*v);
        const float right=b.tick(.91f*send-.28f*u-.96f*v);
        return .52f*rumble.high(pickup.tick(band.tick(left+right)));
    }
};

class AmpChannel {
    Oversampler os;
    OnePole inputHP, preLow, bright, interHP, interLow, envelope, postHP;
    OnePole cabHP, air;
    Biquad tightHP, sparkle, bite, cabBody,cabChime,cabLP,cabLP2;
    Room room,postRoom;
    SpringTank spring,postSpring;
    float previousReturn{},sendSum{};
public:
    void prepare(double sr,int ch) {
        os.reset(); double fs=sr*4.;
        inputHP.init(37.f,fs);preLow.init(240.f,fs);bright.init(1450.f,fs);
        interHP.init(72.f,fs);interLow.init(6500.f,fs);
        tightHP.highpass(128.f,.63f,fs);
        air.init(6200.f,fs);
        sparkle.peak(3900.f,.85f,12.f,fs);
        bite.peak(2050.f,.85f,9.f,fs);
        envelope.init(18.f,fs);postHP.init(22.f,fs);
        cabHP.init(74.f,sr); cabBody.peak(128.f,1.1f,4.0f,sr);
        cabChime.peak(2150.f,.67f,-1.5f,sr);
        cabLP.lowpass(5100.f,.84f,sr);cabLP2.lowpass(6500.f,.71f,sr);
        previousReturn=sendSum=0.f;
        spring.prepare(sr,ch);postSpring.prepare(sr,ch);
        room.prepare(sr,ch);postRoom.prepare(sr,ch);
    }
    float tick(float in,float gain,float bass,float treble,float master,float tight,
               float springLevel,float after) noexcept {
        // Average the four preamp phases into the driver. Interpolate the
        // return into the Vox power stage, as in the Princeton's Before path.
        const float wet=springLevel*spring.tick(.25f*sendSum*(1.f-after));
        const float step=.25f*(wet-previousReturn);
        sendSum=0.f;
        // Crossfade fixed filters so moving Gain never retunes a live biquad.
        const float edge=std::clamp((gain-6.f)/11.f,0.f,1.f);
        const float bias=(.14f+.26f*edge)*(1.f-tight)+.035f*tight;
        const float offset=.10f*(1.f-tight);
        const float zero=tight==0.f ? .099667995f : std::tanh(offset);
        const float rest=std::tanh(bias);
        return os.tick(in,[&](float x) {
            x=inputHP.high(x);
            const float filtered=tightHP.tick(x);
            x+=tight*(.96f*filtered-x);
            const float lows=preLow.low(x), highs=bright.high(x);
            x+=((bass-1.f)+edge*(std::max(0.f,bass-1.f)-.18f))*lows+(1.65f*treble-1.f)*highs;
            const float preamp=interLow.low(interHP.high(std::tanh(x*gain*(1.f+.20f*tight)+bias)-rest));
            sendSum+=std::tanh(1.6f*preamp);
            previousReturn+=step;
            const float a=preamp+previousReturn;
            const float e=envelope.low(std::abs(a)*master);
            const float b=a*master/(1.f+(.16f+.48f*edge+.12f*tight)*e);
            const float stage=postHP.high(.86f*(std::tanh(b+offset)-zero)+.11f*a);
            const float clean=sparkle.tick(stage), pushed=bite.tick(stage);
            const float direct=stage+.96f*air.high(stage);
            return .36f*(clean+edge*(pushed-clean))*(1.f-tight)+.48f*direct*tight;
        });
    }
    // Ramp the sends independently so an existing tail can decay in place.
    float ambience(float y,float verb,float after) noexcept {
        return y+verb*room.tick(y*(1.f-after));
    }
    float postAmbience(float y,float verb,float after,float springLevel) noexcept {
        return y+verb*postRoom.tick(y*after)+springLevel*postSpring.tick(1.6f*y*after);
    }
    float finish(float y,float cab,float ir,float mix,float irGain) noexcept {
        float c=cabLP2.tick(cabLP.tick(cabChime.tick(cabBody.tick(cabHP.high(y)))));
        if(mix>0.f) c+=mix*(ir*irGain-c);
        return y+cab*(c-y);
    }
};

class AmpEngine {
    std::array<AmpChannel,2> channel;
    Smoother input,gain,bass,treble,master,reverb,output,cab,tightMode,position,irGain;
    float springMix{},springStep{};
    bool useSpring{};
    static float drive(float x) noexcept {
        x=legacyGainFromDial(x)*.1f;
        return 1.5f+3.f*x+53.f*x*x;
    }
    static float power(float x) noexcept {
        x=std::clamp(x,0.f,10.f)*.1f;
        return .38f+2.35f*x*x;
    }
    static float tone(float x) noexcept { return dbGain((std::clamp(x,0.f,10.f)-5.f)*1.6f); }
    static float wet(float x) noexcept { return .055f*std::clamp(x,0.f,10.f); }
public:
    static constexpr int latencySamples=Oversampler::latency;
    void prepare(double sr,Controls c={}) {
        for(int i=0;i<2;++i)channel[static_cast<std::size_t>(i)].prepare(sr,i);
        input.reset(dbGain(c.input),sr); gain.reset(drive(c.gain),sr);
        bass.reset(tone(c.bass),sr);treble.reset(tone(c.treble),sr);master.reset(power(c.master),sr);
        useSpring=c.spring;
        springMix=useSpring?1.f:0.f;
        springStep=static_cast<float>(1./(.035*sr));
        position.reset(c.reverbAfter?1.f:0.f,sr);
        irGain.reset(dbGain(std::clamp(c.irLevel,-18.f,6.f)),sr);
        reverb.reset(wet(c.reverb),sr);output.reset(dbGain(c.output),sr);cab.reset(c.cabinet?1.f:0.f,sr);tightMode.reset(c.tight?1.f:0.f,sr);
    }
    void setControls(Controls c) noexcept {
        input.target=dbGain(c.input);gain.target=drive(c.gain);bass.target=tone(c.bass);treble.target=tone(c.treble);
        useSpring=c.spring;
        position.target=c.reverbAfter?1.f:0.f;
        irGain.target=dbGain(std::clamp(c.irLevel,-18.f,6.f));
        master.target=power(c.master);reverb.target=wet(c.reverb);output.target=dbGain(c.output);cab.target=c.cabinet?1.f:0.f;tightMode.target=c.tight?1.f:0.f;
    }
    // Process mono, stereo or mono -> stereo without allocation, locking or file access.
    template<class Cabinet>
    void processWithCabinet(float* const* outputs,int outChannels,int inChannels,int n,Cabinet&& cabinet) noexcept {
        constexpr int capacity=256;
        float after[capacity],amount[capacity],springLevel[capacity];
        float dry[2][capacity],wetL[capacity],wetR[capacity],mix[capacity];
        float* wetChannels[]={wetL,wetR};
        for(int offset=0;offset<n;offset+=capacity) {
            const int size=std::min(capacity,n-offset);
            for(int i=0;i<size;++i) {
                const float in=input.tick(),g=gain.tick(),b=bass.tick(),t=treble.tick(),
                            m=master.tick(),tight=tightMode.tick();
                // Keep both tails running and crossfade only their returns.
                springMix=std::clamp(springMix+(useSpring?springStep:-springStep),0.f,1.f);
                const float level=reverb.tick();
                amount[i]=level*(1.f-springMix);
                springLevel[i]=level*(.105f/.055f)*springMix;
                after[i]=position.tick();
                for(int ch=0;ch<outChannels;++ch) {
                    const float x=std::clamp(finite(outputs[ch%inChannels][offset+i])*in,-16.f,16.f);
                    auto& stage=channel[static_cast<size_t>(ch)];
                    wetChannels[ch][i]=dry[ch][i]=stage.ambience(stage.tick(x,g,b,t,m,tight,springLevel[i],after[i]),amount[i],after[i]);
                }
            }
            cabinet(wetChannels,outChannels,size,mix);
            for(int i=0;i<size;++i) {
                const float o=output.tick(),c=cab.tick(),irTrim=irGain.tick();
                for(int ch=0;ch<outChannels;++ch) {
                    auto& stage=channel[static_cast<size_t>(ch)];
                    const float filtered=stage.finish(dry[ch][i],c,wetChannels[ch][i],mix[i],irTrim);
                    outputs[ch][offset+i]=stage.postAmbience(filtered,amount[i],after[i],springLevel[i])*o;
                }
            }
        }
    }
    void process(float* const* outputs,int outChannels,int inChannels,int n) noexcept {
        processWithCabinet(outputs,outChannels,inChannels,n,
            [](float**,int,int size,float* mix){std::fill_n(mix,size,0.f);});
    }
};
} // namespace yodo
