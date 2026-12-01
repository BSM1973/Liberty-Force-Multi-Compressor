#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Dynamics.h"
#include <array>

class ForceMultiCompressorAudioProcessor final : public juce::AudioProcessor {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    ForceMultiCompressorAudioProcessor();
    ~ForceMultiCompressorAudioProcessor() override=default;
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override{return true;}
    const juce::String getName() const override{return JucePlugin_Name;}
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override{return 0.0;}
    int getNumPrograms() override{return 100;}
    int getCurrentProgram() override{return currentProgram;}
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    APVTS state;
    std::atomic<float> inputMeter{0},outputMeter{0};
    std::array<std::atomic<float>,5> reductionMeters{};
    static juce::String bandId(int,const char*);
private:
    static APVTS::ParameterLayout createParameterLayout();
    float value(const juce::String&) const noexcept;
    bool enabled(const juce::String&) const noexcept;
    void setParameter(const juce::String&,float);
    void applyPreset(int);
    std::array<std::array<force::ComplementarySplit,2>,4> crossovers{};
    std::array<float,4> configuredCrossoverHz{-1.0f,-1.0f,-1.0f,-1.0f};
    int configuredCrossoverOrder=-1;
    std::array<std::array<force::Compressor,2>,5> compressors{};
    juce::AudioBuffer<float> dryBuffer;
    juce::SmoothedValue<float> inputGain,outputGain,wet;
    double sampleRate=48000.0;
    int currentProgram=0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ForceMultiCompressorAudioProcessor)
};
