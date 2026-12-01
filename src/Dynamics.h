#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace force {
struct Biquad {
    double b0=1, b1=0, b2=0, a1=0, a2=0;
    double z1=0, z2=0;
    void set(double frequency, double sampleRate, bool highPass) noexcept {
        const double f=std::clamp(frequency, 10.0, sampleRate*0.45);
        const double w=2.0*3.14159265358979323846*f/sampleRate;
        const double c=std::cos(w), s=std::sin(w), alpha=s*0.7071067811865476;
        const double a0=1.0+alpha;
        if(highPass){b0=(1+c)*0.5/a0;b1=-(1+c)/a0;b2=b0;}
        else {b0=(1-c)*0.5/a0;b1=(1-c)/a0;b2=b0;}
        a1=(-2*c)/a0;a2=(1-alpha)/a0;
    }
    float process(float x) noexcept {
        const double y=b0*x+z1;
        z1=b1*x-a1*y+z2; z2=b2*x-a2*y;
        return static_cast<float>(y);
    }
    void reset() noexcept { z1=z2=0; }
};

struct LR4Split {
    std::array<Biquad,4> low{}, high{};
    int sections=2;
    void set(double frequency,double sampleRate,int order=2) noexcept {
        sections=std::clamp(order,1,4);
        for(auto& f:low) f.set(frequency,sampleRate,false);
        for(auto& f:high) f.set(frequency,sampleRate,true);
    }
    void process(float input,float& lowOut,float& highOut) noexcept {
        lowOut=input;highOut=input;for(int i=0;i<sections;++i){lowOut=low[static_cast<size_t>(i)].process(lowOut);highOut=high[static_cast<size_t>(i)].process(highOut);}
    }
    void reset() noexcept { for(auto& f:low)f.reset();for(auto& f:high)f.reset(); }
};

enum class Circuit { clean, vca, fet, opto, variMu, adaptive };
struct Compressor {
    float envelope=0, hpState=0, gainReductionDb=0;
    float process(float input,float detector,float sampleRate,float threshold,float ratio,float attackMs,float releaseMs,float kneeDb,float makeupDb,float mix,float hpHz,Circuit circuit) noexcept {
        const float hpAlpha=std::exp(-6.28318530718f*std::clamp(hpHz,0.0f,sampleRate*0.45f)/sampleRate);
        hpState=hpAlpha*hpState+(1.0f-hpAlpha)*detector;
        float sensed=std::abs(detector-hpState);
        float attackScale=1.0f,releaseScale=1.0f,kneeScale=1.0f;
        switch(circuit){case Circuit::vca:attackScale=.72f;releaseScale=.82f;break;case Circuit::fet:attackScale=.25f;releaseScale=.55f;break;case Circuit::opto:attackScale=3.0f;releaseScale=2.4f;kneeScale=1.5f;break;case Circuit::variMu:attackScale=1.8f;releaseScale=1.6f;kneeScale=2.0f;break;case Circuit::adaptive:attackScale=.9f;releaseScale=1.2f;kneeScale=1.8f;break;default:break;}
        const float ms=sensed>envelope?attackMs*attackScale:releaseMs*releaseScale;
        const float coeff=std::exp(-1.0f/(std::max(.1f,ms)*.001f*sampleRate));
        envelope=coeff*envelope+(1.0f-coeff)*sensed;
        const float level=20.0f*std::log10(std::max(envelope,1.0e-9f));
        float over=level-threshold;
        const float knee=std::max(0.0f,kneeDb*kneeScale);
        float reduction=0.0f;
        if(knee>0.0f && over>-knee*.5f && over<knee*.5f){const float x=over+knee*.5f;reduction=(1.0f/ratio-1.0f)*(x*x)/(2.0f*knee);}
        else if(over>=knee*.5f) reduction=(threshold+over/ratio-level);
        gainReductionDb=std::max(0.0f,-reduction);
        const float gainDb=std::min(0.0f,reduction)+makeupDb;
        const float gain=std::pow(10.0f,gainDb/20.0f);
        return input*(1.0f-mix+mix*gain);
    }
    void reset() noexcept { envelope=hpState=gainReductionDb=0; }
};
}
