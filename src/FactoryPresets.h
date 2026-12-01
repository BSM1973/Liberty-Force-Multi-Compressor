#pragma once
#include <juce_core/juce_core.h>
#include <array>

namespace force {
inline std::array<juce::String,100> factoryPresetNames(){
    std::array<juce::String,100> result{};
    constexpr const char* sources[]={"Vocal","Drum Bus","Kick & Bass","Bass Guitar","Electric Guitar","Acoustic","Piano & Keys","Mix Bus","Mastering","Broadcast"};
    constexpr const char* flavors[]={"Clean","Gentle","Punch","Warm","Bright","Dense","Wide","Transparent","Vintage","Adaptive"};
    for(int i=0;i<100;++i)
        result[static_cast<size_t>(i)]=juce::String(sources[i/10])+" — "+flavors[i%10];
    return result;
}
}
