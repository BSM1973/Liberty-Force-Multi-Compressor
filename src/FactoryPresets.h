#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>

namespace force {
struct FactoryBandSettings {
    float threshold=-18.0f,ratio=2.0f,attack=20.0f,release=150.0f,knee=6.0f,makeup=0.0f,mix=100.0f,sidechainHz=20.0f;
    int circuit=0;
    bool sidechainEnabled=false;
};
struct FactoryPresetSettings {
    int bandsChoice=1,slopeChoice=1;
    std::array<float,4> crossovers{120.0f,1000.0f,5000.0f,10000.0f};
    float stereoLink=100.0f,wet=100.0f;
    std::array<FactoryBandSettings,5> bands{};
};
inline std::array<juce::String,100> factoryPresetNames(){
    std::array<juce::String,100> result{};
    constexpr const char* sources[]={"Vocal","Drum Bus","Kick & Bass","Bass Guitar","Electric Guitar","Acoustic","Piano & Keys","Mix Bus","Mastering","Broadcast"};
    constexpr const char* flavors[]={"Clean","Gentle","Punch","Warm","Bright","Dense","Wide","Transparent","Vintage","Adaptive"};
    for(int i=0;i<100;++i)
        result[static_cast<size_t>(i)]=juce::String(sources[i/10])+" — "+flavors[i%10];
    return result;
}
inline FactoryPresetSettings factoryPresetSettings(int index){
    static constexpr float thresholdBase[]={-22.0f,-14.0f,-17.0f,-20.0f,-21.0f,-24.0f,-23.0f,-16.0f,-14.0f,-19.0f};
    static constexpr float ratioBase[]={3.2f,4.0f,4.5f,3.0f,2.5f,2.3f,2.2f,2.0f,1.8f,2.8f};
    static constexpr float attackBase[]={8.0f,4.0f,3.0f,8.0f,7.0f,12.0f,10.0f,20.0f,30.0f,4.0f};
    static constexpr float releaseBase[]={95.0f,90.0f,70.0f,120.0f,100.0f,160.0f,140.0f,180.0f,220.0f,100.0f};
    static constexpr int bandChoices[]={1,2,2,1,0,0,0,2,2,1};
    static constexpr int circuitByFlavor[]={0,1,2,3,0,4,5,0,4,5};
    static constexpr float flavorRatio[]={0.80f,0.65f,1.35f,1.0f,0.95f,1.50f,1.20f,0.70f,1.15f,0.95f};
    static constexpr float flavorAttack[]={1.0f,1.6f,0.65f,1.2f,0.85f,0.45f,0.8f,1.8f,1.7f,1.0f};
    static constexpr float flavorRelease[]={1.0f,1.5f,0.70f,1.2f,0.9f,0.7f,1.1f,1.7f,1.8f,1.3f};
    static constexpr float flavorThreshold[]={0.0f,2.0f,-3.0f,-1.0f,0.0f,-2.0f,1.0f,1.0f,-1.0f,-1.0f};
    static constexpr float flavorKnee[]={6.0f,12.0f,2.0f,8.0f,5.0f,1.0f,8.0f,10.0f,3.0f,12.0f};
    static constexpr float flavorMix[]={100.0f,82.0f,100.0f,100.0f,100.0f,100.0f,92.0f,78.0f,90.0f,86.0f};
    static constexpr float crossover1[]={120.0f,90.0f,100.0f,120.0f,140.0f,180.0f,150.0f,120.0f,120.0f,100.0f};
    static constexpr float crossover2[]={1000.0f,800.0f,900.0f,900.0f,1000.0f,1200.0f,1200.0f,1000.0f,1000.0f,800.0f};
    static constexpr float crossover3[]={5000.0f,5000.0f,4500.0f,5000.0f,6000.0f,7000.0f,7500.0f,6000.0f,6500.0f,5000.0f};
    static constexpr float stereoLinkBySource[]={85.0f,65.0f,80.0f,85.0f,90.0f,100.0f,100.0f,100.0f,100.0f,100.0f};
    static constexpr float bandThresholdOffset[]={-3.0f,-1.0f,0.0f,1.0f,2.0f};
    const int preset=std::clamp(index,0,99),source=preset/10,flavor=preset%10,circuit=circuitByFlavor[flavor];
    FactoryPresetSettings result;
    result.bandsChoice=bandChoices[source];
    result.slopeChoice=(flavor==2||flavor==5)?2:(flavor==0||flavor==7?1:0);
    result.crossovers={crossover1[source],crossover2[source],crossover3[source],10000.0f};
    result.stereoLink=stereoLinkBySource[source];
    result.wet=100.0f;
    const float ratio=ratioBase[source]*flavorRatio[flavor];
    const float attack=attackBase[source]*flavorAttack[flavor];
    const float release=releaseBase[source]*flavorRelease[flavor];
    for(int band=0;band<5;++band){
        auto& settings=result.bands[static_cast<size_t>(band)];
        settings.threshold=std::clamp(thresholdBase[source]+flavorThreshold[flavor]+bandThresholdOffset[band],-60.0f,0.0f);
        settings.ratio=std::clamp(ratio+(band==0?0.35f:band==4?-0.25f:0.0f),1.0f,20.0f);
        settings.attack=std::clamp(attack*(1.0f+0.12f*band),0.1f,200.0f);
        settings.release=std::clamp(release*(1.0f+0.08f*band),5.0f,1000.0f);
        settings.knee=flavorKnee[flavor];
        settings.makeup=std::clamp((thresholdBase[source]+18.0f)*-0.18f+(flavor==2||flavor==5?1.0f:0.0f),-24.0f,24.0f);
        settings.mix=flavorMix[flavor];
        settings.circuit=circuit;
        settings.sidechainEnabled=(source==1||source==2||source==3)&&band>0&&band<4;
        settings.sidechainHz=source==2?80.0f:source==1?60.0f:100.0f;
    }
    return result;
}
}
