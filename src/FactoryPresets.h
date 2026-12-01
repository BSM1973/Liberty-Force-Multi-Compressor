#pragma once
#include <juce_core/juce_core.h>
#include <array>

namespace force {
inline std::array<juce::String,100> factoryPresetNames(){
    std::array<juce::String,100> result{};
    constexpr const char* sources[]={"Vocal","Drum Bus","Kick & Bass","Bass Guitar","Electric Guitar","Acoustic","Piano & Keys","Mix Bus","Mastering","Broadcast"};
    constexpr const char* flavors[]={"Clean","Gentle","Punch","Warm","Bright","Dense","Wide","Transparent","Vintage","Adaptive"};
    result[0]="Custom settings";
    for(int i=1;i<100;++i) result[static_cast<size_t>(i)]=juce::String(sources[(i-1)/10])+" — "+flavors[(i-1)%10]+(i>50?" "+juce::String((i-1)/50+1):juce::String{});
    return result;
}
}
