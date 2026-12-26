#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace yodo {
// One producer, one display reader. A slow editor can drop frames, never audio.
class GuitarTuner {
    static constexpr unsigned capacity=32768,mask=capacity-1;
    static_assert(std::atomic<float>::is_always_lock_free);
    std::array<std::atomic<float>,capacity> left{},right{};
    std::atomic<unsigned> published{},rate{48000};
    unsigned cursor=0;
public:
    std::atomic<bool> enabled{false};
    void prepare(double sr) noexcept {
        rate.store(static_cast<unsigned>(sr));
        cursor=0;
        published.store(0);
    }
    void capture(const float* l,const float* r,int n) noexcept {
        if(!enabled.load(std::memory_order_relaxed)) return;
        for(int i=0;i<n;++i) {
            const unsigned j=cursor++ & mask;
            left[j].store(l[i],std::memory_order_relaxed);
            right[j].store(r?r[i]:0.f,std::memory_order_relaxed);
        }
        published.store(cursor,std::memory_order_release);
    }
    unsigned position() const { return published.load(std::memory_order_acquire); }

    // Average to roughly 16 kHz, then find the first strong periodic match.
    // Analyse one channel so opposite stereo polarities cannot cancel.
    double frequency() const {
        const unsigned end=position(),sr=rate.load();
        const unsigned stride=std::max(1u,sr/16000);
        constexpr unsigned size=1536;
        if(end<size*stride || size*stride>capacity || sr<8000) return 0.;
        std::array<double,size> a{},b{};
        double aa=0,bb=0;
        unsigned start=end-size*stride;
        for(unsigned i=0;i<size;++i) {
            for(unsigned k=0;k<stride;++k) {
                unsigned j=start++ & mask;
                a[i]+=left[j].load(std::memory_order_relaxed);
                b[i]+=right[j].load(std::memory_order_relaxed);
            }
            aa+=a[i]*a[i];bb+=b[i]*b[i];
        }
        if(position()-end>capacity-size*stride) return 0.;
        auto& x=aa>=bb?a:b;
        double mean=0;
        for(double v:x) mean+=v/size;
        double energy=0;
        for(double& v:x) {v-=mean;energy+=v*v;}
        if(!(energy>size*stride*stride*1.e-7)) return 0.;
        const double fs=double(sr)/stride;
        const int low=std::max(2,int(fs/1400.)),high=std::min(600,int(fs/55.));
        std::array<double,602> diff{};
        for(int lag=low-1;lag<=high+1;++lag) {
            double sum=0,power=0;
            for(unsigned i=0;i<920;++i) {
                const double u=x[i],v=x[i+static_cast<unsigned>(lag)];
                sum+=(u-v)*(u-v);power+=u*u+v*v;
            }
            diff[static_cast<unsigned>(lag)]=sum/(power+1.e-20);
        }
        const auto best=*std::min_element(diff.begin()+low,diff.begin()+high+1);
        for(unsigned j=static_cast<unsigned>(low);j<=static_cast<unsigned>(high);++j) {
            const double l=diff[j-1],m=diff[j],r=diff[j+1];
            if(m>.15 || m>best+.065 || m>=l || m>r) continue;
            const double hz=fs/(j+.5*(l-r)/(l+r-2*m));
            if(hz>=55. && hz<=1400.) return hz;
        }
        return 0.;
    }
};
}
