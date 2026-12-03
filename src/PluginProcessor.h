#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Dynamics.h"
#include <array>
#include <cstdint>
#include <juce_dsp/juce_dsp.h>

class ForceMultiCompressorAudioProcessor final : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    ForceMultiCompressorAudioProcessor();
    ~ForceMultiCompressorAudioProcessor() override;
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
    int getCurrentProgram() override{return currentProgram.load(std::memory_order_relaxed);}
    bool hasFactoryPresetSelection() const noexcept{return factoryPresetSelected.load(std::memory_order_relaxed);}
    void clearFactoryPresetSelection() noexcept{factoryPresetSelected.store(false,std::memory_order_relaxed);}
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    APVTS state;
    static constexpr int analysisFrameSize=2048;
    bool copyRecentAnalysisBlock(float* inputLeft,float* inputRight,float* outputLeft,float* outputRight,int numSamples) const noexcept;
    std::uint64_t getAnalysisSamplePosition() const noexcept{return analysisPublishedSamples.load(std::memory_order_acquire);}
    std::atomic<float> inputMeter{0},outputMeter{0};
    std::array<std::atomic<float>,5> bandInputMeters{},bandOutputMeters{},reductionMeters{};
    static juce::String bandId(int,const char*);
private:
    void parameterValueChanged(int,float) override;
    void parameterGestureChanged(int,bool) override{}
    static APVTS::ParameterLayout createParameterLayout();
    float value(const juce::String&) const noexcept;
    bool enabled(const juce::String&) const noexcept;
    void setParameter(const juce::String&,float);
    void applyPreset(int);
    std::array<std::array<force::ComplementarySplit,2>,4> crossovers{};
    std::array<float,4> configuredCrossoverHz{-1.0f,-1.0f,-1.0f,-1.0f};
    int configuredCrossoverOrder=-1;
    int configuredSplitCount=0;
    std::array<std::array<force::Compressor,2>,5> compressors{};
    std::array<std::atomic<float>,analysisFrameSize> analysisInputLeftSamples{},analysisInputRightSamples{},analysisOutputLeftSamples{},analysisOutputRightSamples{};
    std::atomic<std::uint64_t> analysisPublishedSamples{0};
    std::uint64_t analysisWritePosition=0;
    struct BandParameterPointers {
        std::atomic<float>* enabled=nullptr;
        std::atomic<float>* bypass=nullptr;
        std::atomic<float>* mute=nullptr;
        std::atomic<float>* solo=nullptr;
        std::atomic<float>* circuit=nullptr;
        std::atomic<float>* threshold=nullptr;
        std::atomic<float>* ratio=nullptr;
        std::atomic<float>* attack=nullptr;
        std::atomic<float>* release=nullptr;
        std::atomic<float>* knee=nullptr;
        std::atomic<float>* makeup=nullptr;
        std::atomic<float>* mix=nullptr;
        std::atomic<float>* sidechainOn=nullptr;
        std::atomic<float>* sidechainHp=nullptr;
    };
    struct BandSmoothers {
        juce::SmoothedValue<float> threshold,ratio,attack,release,knee,makeup,mix,sidechainPole,sidechainMix,compression,audibility;
        void reset(double sampleRate,double seconds) {
            for(auto* smoother:{&threshold,&ratio,&attack,&release,&knee,&makeup,&mix,&sidechainPole,&sidechainMix,&compression,&audibility})smoother->reset(sampleRate,seconds);
        }
    };
    std::array<BandParameterPointers,5> bandParameterPointers{};
    struct MasterParameterPointers {
        std::atomic<float>* input=nullptr;
        std::atomic<float>* output=nullptr;
        std::atomic<float>* wet=nullptr;
        std::atomic<float>* stereoLink=nullptr;
        std::atomic<float>* channelMode=nullptr;
        std::atomic<float>* oversampling=nullptr;
        std::atomic<float>* bands=nullptr;
        std::atomic<float>* slope=nullptr;
        std::atomic<float>* bypass=nullptr;
        std::array<std::atomic<float>*,4> crossovers{};
    } masterParameterPointers{};
    std::array<BandSmoothers,5> bandSmoothers;
    juce::SmoothedValue<float> inputGain,outputGain,wet,stereoLinkSmoother,masterBypassSmoother;
    juce::dsp::Oversampling<float> oversampler2x{2,1,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true};
    juce::dsp::Oversampling<float> oversampler4x{2,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true};
    static constexpr size_t oversamplingDelayCapacity=128;
    std::array<int,3> oversamplingLatencySamples{};
    std::array<std::array<float,oversamplingDelayCapacity>,2> oversamplingDelayBuffer{};
    size_t oversamplingDelayWrite=0;
    int fixedOversamplingLatencySamples=0;
    int extraOversamplingDelaySamples=0;
    double hostSampleRate=48000.0;
    double sampleRate=48000.0;
    int activeOversamplingChoice=0;
    std::atomic<int> currentProgram{0};
    std::atomic<bool> factoryPresetSelected{false};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ForceMultiCompressorAudioProcessor)
};
