#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace force {
inline float finiteValue(float value,float fallback) noexcept { return std::isfinite(value)?value:fallback; }
inline double safeSampleRate(double rate) noexcept { return std::isfinite(rate)&&rate>=1000.0?std::min(rate,768000.0):48000.0; }
inline float finiteSample(float sample) noexcept { return finiteValue(sample,0.0f); }

struct Biquad {
    double b0=1, b1=0, b2=0, a1=0, a2=0;
    double z1=0, z2=0;
    void set(double frequency, double sampleRate, bool highPass, double q=0.7071067811865476) noexcept {
        const double safeRate=std::isfinite(sampleRate)&&sampleRate>=1000.0?std::min(sampleRate,768000.0):48000.0;
        const double safeFrequency=std::isfinite(frequency)?frequency:1000.0;
        const double f=std::clamp(safeFrequency, 10.0, safeRate*0.45);
        sampleRate=safeRate;
        const double w=2.0*3.14159265358979323846*f/sampleRate;
        const double safeQ=std::clamp(std::isfinite(q)?q:0.7071067811865476,0.1,20.0);
        const double c=std::cos(w), s=std::sin(w), alpha=s/(2.0*safeQ);
        const double a0=1.0+alpha;
        if(highPass){b0=(1+c)*0.5/a0;b1=-(1+c)/a0;b2=b0;}
        else {b0=(1-c)*0.5/a0;b1=(1-c)/a0;b2=b0;}
        a1=(-2*c)/a0;a2=(1-alpha)/a0;
    }
    float process(float x) noexcept {
        if(!std::isfinite(x)){reset();return 0.0f;}
        const double y=b0*static_cast<double>(x)+z1;
        const double nextZ1=b1*static_cast<double>(x)-a1*y+z2;
        const double nextZ2=b2*static_cast<double>(x)-a2*y;
        if(!std::isfinite(y)||std::abs(y)>std::numeric_limits<float>::max()||!std::isfinite(nextZ1)||!std::isfinite(nextZ2)){reset();return 0.0f;}
        z1=nextZ1;z2=nextZ2;
        return static_cast<float>(y);
    }
    void reset() noexcept { z1=z2=0; }
};

inline std::array<float,4> constrainCrossovers(std::array<float,4> requested,int splitCount,float minimum=20.0f,float maximum=20000.0f) noexcept {
    const int count=std::clamp(splitCount,0,4);
    float previous=minimum;
    for(int i=0;i<count;++i){
        const int remaining=count-i-1;
        const float lower=i==0?minimum:previous+std::max(1.0f,previous*.01f);
        const float upper=std::min(maximum-static_cast<float>(remaining),maximum/std::pow(1.02f,static_cast<float>(remaining)));
        const float fraction=static_cast<float>(i+1)/static_cast<float>(count+1);
        const float fallback=minimum*std::pow(maximum/minimum,fraction);
        const float candidate=std::isfinite(requested[static_cast<size_t>(i)])?requested[static_cast<size_t>(i)]:fallback;
        requested[static_cast<size_t>(i)]=std::clamp(candidate,lower,upper);
        previous=requested[static_cast<size_t>(i)];
    }
    return requested;
}

struct ComplementarySplit {
    std::array<Biquad,4> low{};
    int sections=2;
    void set(double frequency,double sampleRate,int order=2) noexcept {
        sections=std::clamp(order,1,4);
        constexpr double pi=3.14159265358979323846;
        for(int i=0;i<sections;++i){
            const double angle=pi*(2.0*static_cast<double>(i)+1.0)/(4.0*static_cast<double>(sections));
            const double q=1.0/(2.0*std::cos(angle));
            low[static_cast<size_t>(i)].set(frequency,sampleRate,false,q);
        }
    }
    void process(float input,float& lowOut,float& highOut) noexcept {
        if(!std::isfinite(input)){reset();input=0.0f;}
        lowOut=input;
        for(int i=0;i<sections;++i) lowOut=low[static_cast<size_t>(i)].process(lowOut);
        highOut=input-lowOut;
    }
    void reset() noexcept { for(auto& f:low)f.reset(); }
};

enum class Circuit { clean, vca, fet, opto, variMu, adaptive };
inline float sidechainHighPassPole(float sampleRate,float cutoffHz) noexcept {
    const float rate=std::isfinite(sampleRate)&&sampleRate>=1000.0f?std::min(sampleRate,768000.0f):48000.0f;
    const float frequency=std::clamp(std::isfinite(cutoffHz)?cutoffHz:20.0f,10.0f,rate*.45f);
    const float warped=std::tan(3.14159265359f*frequency/rate);
    return (1.0f-warped)/(1.0f+warped);
}

struct Compressor {
    float filterSidechainWithCoefficient(float input,float coefficient,float amount) noexcept {
        if(!std::isfinite(input)){sidechainInputState=sidechainOutputState=0.0f;return 0.0f;}
        coefficient=std::clamp(finiteValue(coefficient,0.0f),-.99f,.999f);
        amount=std::clamp(finiteValue(amount,0.0f),0.0f,1.0f);
        const double filtered=((1.0+coefficient)*.5)*(static_cast<double>(input)-sidechainInputState)+static_cast<double>(coefficient)*sidechainOutputState;
        if(!std::isfinite(filtered)||std::abs(filtered)>std::numeric_limits<float>::max()){sidechainInputState=sidechainOutputState=0.0f;return 0.0f;}
        sidechainInputState=input;sidechainOutputState=static_cast<float>(filtered);
        return input+(sidechainOutputState-input)*amount;
    }
    float envelope=0, slowEnvelope=0, rmsEnvelope=0, sidechainInputState=0, sidechainOutputState=0, activity=0, gainReductionDb=0;
    float adaptiveActivitySampleRate=0.0f, adaptiveActivityCoefficient=0.0f;
    float sidechainFilterSampleRate=0.0f, sidechainFilterFrequency=0.0f, sidechainFilterCoefficient=1.0f;
    float filterSidechain(float input,float sampleRate,float hpHz) noexcept {
        input=std::isfinite(input)?input:0.0f;
        sampleRate=std::isfinite(sampleRate)&&sampleRate>=1000.0f?sampleRate:48000.0f;
        hpHz=std::clamp(std::isfinite(hpHz)?hpHz:0.0f,0.0f,sampleRate*.45f);
        if(hpHz<=0.0f){sidechainInputState=input;sidechainOutputState=0.0f;return input;}
        if(sampleRate!=sidechainFilterSampleRate||hpHz!=sidechainFilterFrequency){
            sidechainFilterSampleRate=sampleRate;
            sidechainFilterFrequency=hpHz;
            sidechainFilterCoefficient=sidechainHighPassPole(sampleRate,hpHz);
        }
        return filterSidechainWithCoefficient(input,sidechainFilterCoefficient,1.0f);
    }
    float process(float input,float detector,float sampleRate,float threshold,float ratio,float attackMs,float releaseMs,float kneeDb,float makeupDb,float mix,Circuit circuit) noexcept {
        input=std::isfinite(input)?input:0.0f;
        detector=std::isfinite(detector)?detector:0.0f;
        sampleRate=std::isfinite(sampleRate)&&sampleRate>0.0f?sampleRate:48000.0f;
        threshold=std::clamp(std::isfinite(threshold)?threshold:-18.0f,-60.0f,0.0f);
        ratio=std::clamp(std::isfinite(ratio)?ratio:1.0f,1.0f,20.0f);
        attackMs=std::clamp(std::isfinite(attackMs)?attackMs:20.0f,.1f,200.0f);
        releaseMs=std::clamp(std::isfinite(releaseMs)?releaseMs:150.0f,5.0f,1000.0f);
        kneeDb=std::clamp(std::isfinite(kneeDb)?kneeDb:0.0f,0.0f,24.0f);
        makeupDb=std::clamp(std::isfinite(makeupDb)?makeupDb:0.0f,-24.0f,24.0f);
        mix=std::clamp(std::isfinite(mix)?mix:1.0f,0.0f,1.0f);
        const float peak=std::abs(detector);
        const float safeRate=std::max(1000.0f,sampleRate);
        const float baseAttack=std::max(.1f,attackMs),baseRelease=std::max(1.0f,releaseMs);
        float attackScale=1.0f,releaseScale=1.0f,kneeScale=1.0f,sensed=peak,effectiveRatio=std::max(1.0f,ratio);
        switch(circuit){
            case Circuit::clean: break;
            case Circuit::vca: {
                const float energy=peak*peak;
                const float rmsMs=energy>rmsEnvelope?baseAttack*1.35f:baseRelease*.85f;
                const float rmsCoeff=std::exp(-1.0f/(std::max(.1f,rmsMs)*.001f*safeRate));
                rmsEnvelope=rmsCoeff*rmsEnvelope+(1.0f-rmsCoeff)*energy;
                sensed=std::sqrt(std::max(0.0f,rmsEnvelope));
                attackScale=.8f;releaseScale=.9f;
                break;
            }
            case Circuit::fet: {
                attackScale=std::clamp(.24f/(1.0f+peak*2.5f),.07f,.24f);
                releaseScale=.52f;
                kneeScale=.65f;
                break;
            }
            case Circuit::opto: {
                attackScale=2.4f;releaseScale=2.8f;kneeScale=1.55f;
                const float slowMs=peak>slowEnvelope?baseAttack*2.0f:baseRelease*3.2f;
                const float slowCoeff=std::exp(-1.0f/(std::max(.1f,slowMs)*.001f*safeRate));
                slowEnvelope=slowCoeff*slowEnvelope+(1.0f-slowCoeff)*peak;
                break;
            }
            case Circuit::variMu:
                attackScale=1.8f;releaseScale=1.7f;kneeScale=2.0f;
                break;
            case Circuit::adaptive: {
                if(adaptiveActivitySampleRate!=safeRate){
                    adaptiveActivitySampleRate=safeRate;
                    adaptiveActivityCoefficient=1.0f-std::exp(-1.0f/(8.0e-3f*safeRate));
                }
                activity+=adaptiveActivityCoefficient*(std::abs(peak-envelope)-activity);
                attackScale=std::clamp(.65f+activity*2.0f,.65f,1.5f);
                releaseScale=std::clamp(2.2f-activity*5.0f,.55f,2.2f);
                kneeScale=1.5f;
                break;
            }
        }
        const float ms=sensed>envelope?baseAttack*attackScale:baseRelease*releaseScale;
        const float coeff=std::exp(-1.0f/(std::max(.1f,ms)*.001f*safeRate));
        envelope=coeff*envelope+(1.0f-coeff)*sensed;
        float detectedEnvelope=envelope;
        if(circuit==Circuit::opto) detectedEnvelope=.68f*envelope+.32f*slowEnvelope;
        const float level=20.0f*std::log10(std::max(detectedEnvelope,1.0e-9f));
        float over=level-threshold;
        const float knee=std::max(0.0f,kneeDb*kneeScale);
        if(circuit==Circuit::variMu){const float blend=knee>0.0f?std::clamp((over+knee*.5f)/knee,0.0f,1.0f):std::clamp(over/12.0f,0.0f,1.0f);effectiveRatio=1.0f+(effectiveRatio-1.0f)*(.35f+.65f*blend);}
        float reduction=0.0f;
        if(knee>0.0f && over>-knee*.5f && over<knee*.5f){const float x=over+knee*.5f;reduction=(1.0f/effectiveRatio-1.0f)*(x*x)/(2.0f*knee);}
        else if(over>=knee*.5f) reduction=(threshold+over/effectiveRatio-level);
        gainReductionDb=std::max(0.0f,-reduction);
        const float gainDb=std::min(0.0f,reduction)+makeupDb;
        const float gain=std::pow(10.0f,gainDb/20.0f);
        const double output=static_cast<double>(input)*static_cast<double>(1.0f-mix+mix*gain);
        const double safeOutput=std::clamp(output,-static_cast<double>(std::numeric_limits<float>::max()),static_cast<double>(std::numeric_limits<float>::max()));
        return static_cast<float>(safeOutput);
    }
    void copyGainStateFrom(const Compressor& other) noexcept {
        envelope=other.envelope;slowEnvelope=other.slowEnvelope;rmsEnvelope=other.rmsEnvelope;
        activity=other.activity;gainReductionDb=other.gainReductionDb;
        adaptiveActivitySampleRate=other.adaptiveActivitySampleRate;
        adaptiveActivityCoefficient=other.adaptiveActivityCoefficient;
    }
    void reset() noexcept { envelope=slowEnvelope=rmsEnvelope=sidechainInputState=sidechainOutputState=activity=gainReductionDb=0; }
};
}
