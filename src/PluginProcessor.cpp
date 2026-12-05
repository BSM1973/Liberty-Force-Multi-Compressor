#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"

using APVTS=ForceMultiCompressorAudioProcessor::APVTS;
namespace {
float finiteParameter(const std::atomic<float>* parameter,float fallback) noexcept { return parameter?force::finiteValue(parameter->load(std::memory_order_relaxed),fallback):fallback; }
juce::String bandPrefix(int index){return "band"+juce::String(index+1)+"_";}
juce::String crossId(int index){return "cross"+juce::String(index+1);}
constexpr float crossDefaults[]={120.0f,1000.0f,5000.0f,10000.0f};
// JUCE 8.0.10 AudioParameterBool retains fractional host values.
// AudioParameterInt snaps its range; retain boolean metadata and the original parameter IDs.
class SnappedBoolParameter final : public juce::AudioParameterInt {
public:
    SnappedBoolParameter(const juce::ParameterID& id,const juce::String& name,bool def)
        :juce::AudioParameterInt(id,name,0,1,def?1:0,
          juce::AudioParameterIntAttributes()
            .withStringFromValueFunction([](int v,int){return v!=0?TRANS("On"):TRANS("Off");})
            .withValueFromStringFunction([](const juce::String& text){
                const auto lower=text.trim().toLowerCase();
                if(lower==TRANS("on")||lower==TRANS("yes")||lower==TRANS("true"))return 1;
                if(lower==TRANS("off")||lower==TRANS("no")||lower==TRANS("false"))return 0;
                return text.getIntValue()!=0?1:0;
            })){}
    bool isBoolean() const override{return true;}
    bool isDiscrete() const override{return true;}
    // Define the midpoint explicitly: JUCE's integer roundToInt may round 0.5 to even.
    // AudioParameterInt calls the virtual range in both normalized read and write paths.
    const juce::NormalisableRange<float>& getNormalisableRange() const override{return booleanRange;}
private:
    const juce::NormalisableRange<float> booleanRange{
        0.0f,1.0f,
        [](float,float,float v){return std::isfinite(v)?juce::jlimit(0.0f,1.0f,v):0.0f;},
        [](float,float,float v){return std::isfinite(v)?juce::jlimit(0.0f,1.0f,v):0.0f;},
        [](float,float,float v){return std::isfinite(v)&&v>=0.5f?1.0f:0.0f;}
    };
};
}

juce::String ForceMultiCompressorAudioProcessor::bandId(int band,const char* name){return bandPrefix(band)+name;}
APVTS::ParameterLayout ForceMultiCompressorAudioProcessor::createParameterLayout(){
    APVTS::ParameterLayout p;
    auto addFloat=[&](juce::String id,juce::String name,float lo,float hi,float step,float def){p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,juce::NormalisableRange<float>(lo,hi,step),def));};
    auto addChoice=[&](juce::String id,juce::String name,juce::StringArray choices,int def){p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id,1},name,choices,def));};
    auto addBool=[&](juce::String id,juce::String name,bool def){p.add(std::make_unique<SnappedBoolParameter>(juce::ParameterID{id,1},name,def));};
    addFloat("input","Input",-24,24,.1f,0);addFloat("output","Output",-24,24,.1f,0);addFloat("wet","Dry Wet",0,100,.1f,100);addFloat("stereoLink","Stereo Link",0,100,.1f,100);
    addChoice("channelMode","Channel Mode",{"Stereo","Dual Mono","Mid / Side"},0);addChoice("oversampling","Oversampling",{"1x","2x","4x"},0);addChoice("bands","Bands",{"3","4","5"},1);addChoice("slope","Slope",{"12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct"},1);addBool("bypass","Bypass",false);
    for(int i=0;i<4;++i)addFloat(crossId(i),"Crossover "+juce::String(i+1),20,20000,1,crossDefaults[i]);
    for(int i=0;i<5;++i){const auto b=bandPrefix(i);const auto n=juce::String(i+1)+" ";addBool(b+"enabled",n+"Enabled",true);addBool(b+"solo",n+"Solo",false);addBool(b+"mute",n+"Mute",false);addBool(b+"bypass",n+"Bypass",false);addBool(b+"scHPOn",n+"Sidechain HP enabled",false);addChoice(b+"circuit",n+"Circuit",{"Clean Digital","Vintage VCA","FET","Opto","Vari-Mu","Adaptive"},0);addFloat(b+"threshold",n+"Threshold",-60,0,.1f,-18);addFloat(b+"ratio",n+"Ratio",1,20,.1f,2);addFloat(b+"attack",n+"Attack",.1f,200,.1f,20);addFloat(b+"release",n+"Release",5,1000,1,150);addFloat(b+"knee",n+"Knee",0,24,.1f,6);addFloat(b+"makeup",n+"Makeup",-24,24,.1f,0);addFloat(b+"mix",n+"Mix",0,100,.1f,100);addFloat(b+"scHP",n+"Sidechain HP",20,1000,1,20);}
    return p;
}

ForceMultiCompressorAudioProcessor::ForceMultiCompressorAudioProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),state(*this,nullptr,"FORCE_STATE",createParameterLayout()){
    masterParameterPointers.input=state.getRawParameterValue("input");
    masterParameterPointers.output=state.getRawParameterValue("output");
    masterParameterPointers.wet=state.getRawParameterValue("wet");
    masterParameterPointers.stereoLink=state.getRawParameterValue("stereoLink");
    masterParameterPointers.channelMode=state.getRawParameterValue("channelMode");
    masterParameterPointers.oversampling=state.getRawParameterValue("oversampling");
    masterParameterPointers.bands=state.getRawParameterValue("bands");
    masterParameterPointers.slope=state.getRawParameterValue("slope");
    masterParameterPointers.bypass=state.getRawParameterValue("bypass");
    for(int crossover=0;crossover<4;++crossover)
        masterParameterPointers.crossovers[static_cast<size_t>(crossover)]=state.getRawParameterValue(crossId(crossover));
    for(int b=0;b<5;++b){const auto prefix=bandPrefix(b);auto& p=bandParameterPointers[static_cast<size_t>(b)];p.enabled=state.getRawParameterValue(prefix+"enabled");p.bypass=state.getRawParameterValue(prefix+"bypass");p.mute=state.getRawParameterValue(prefix+"mute");p.solo=state.getRawParameterValue(prefix+"solo");p.circuit=state.getRawParameterValue(prefix+"circuit");p.threshold=state.getRawParameterValue(prefix+"threshold");p.ratio=state.getRawParameterValue(prefix+"ratio");p.attack=state.getRawParameterValue(prefix+"attack");p.release=state.getRawParameterValue(prefix+"release");p.knee=state.getRawParameterValue(prefix+"knee");p.makeup=state.getRawParameterValue(prefix+"makeup");p.mix=state.getRawParameterValue(prefix+"mix");p.sidechainOn=state.getRawParameterValue(prefix+"scHPOn");p.sidechainHp=state.getRawParameterValue(prefix+"scHP");}
    for(auto* parameter:getParameters())parameter->addListener(this);
}
ForceMultiCompressorAudioProcessor::~ForceMultiCompressorAudioProcessor(){for(auto* parameter:getParameters())parameter->removeListener(this);}
void ForceMultiCompressorAudioProcessor::parameterValueChanged(int,float){factoryPresetSelected.store(false,std::memory_order_relaxed);}
bool ForceMultiCompressorAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {const auto in=layouts.getMainInputChannelSet(),out=layouts.getMainOutputChannelSet();return in==out&&(in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo());}
float ForceMultiCompressorAudioProcessor::value(const juce::String& id) const noexcept {if(auto* p=state.getRawParameterValue(id))return force::finiteValue(p->load(std::memory_order_relaxed),0.0f);return 0.0f;}
bool ForceMultiCompressorAudioProcessor::enabled(const juce::String& id) const noexcept{return value(id)>=.5f;}
void ForceMultiCompressorAudioProcessor::setParameter(const juce::String& id,float v){if(auto* p=state.getParameter(id))p->setValueNotifyingHost(p->convertTo0to1(v));}
void ForceMultiCompressorAudioProcessor::prepareToPlay(double sr,int maximumBlockSize){hostSampleRate=force::safeSampleRate(sr);oversampler2x.initProcessing(static_cast<size_t>(std::max(1,maximumBlockSize)));oversampler4x.initProcessing(static_cast<size_t>(std::max(1,maximumBlockSize)));activeOversamplingChoice=std::clamp(static_cast<int>(finiteParameter(masterParameterPointers.oversampling,0.0f)),0,2);oversamplingLatencySamples={0,static_cast<int>(std::lround(oversampler2x.getLatencyInSamples())),static_cast<int>(std::lround(oversampler4x.getLatencyInSamples()))};fixedOversamplingLatencySamples=*std::max_element(oversamplingLatencySamples.begin(),oversamplingLatencySamples.end());extraOversamplingDelaySamples=fixedOversamplingLatencySamples-oversamplingLatencySamples[static_cast<size_t>(activeOversamplingChoice)];setLatencySamples(fixedOversamplingLatencySamples);for(auto& channel:oversamplingDelayBuffer)channel.fill(0.0f);oversamplingDelayWrite=0;const int factor=activeOversamplingChoice==0?1:activeOversamplingChoice==1?2:4;sampleRate=hostSampleRate*factor;inputGain.reset(sampleRate,.02);outputGain.reset(sampleRate,.02);wet.reset(sampleRate,.02);inputGain.setCurrentAndTargetValue(1);outputGain.setCurrentAndTargetValue(1);wet.setCurrentAndTargetValue(1);stereoLinkSmoother.reset(sampleRate,.02);stereoLinkSmoother.setCurrentAndTargetValue(finiteParameter(masterParameterPointers.stereoLink,100.0f)*.01f);masterBypassSmoother.reset(sampleRate,.02);masterBypassSmoother.setCurrentAndTargetValue(finiteParameter(masterParameterPointers.bypass,0.0f)>=.5f?1.0f:0.0f);for(int b=0;b<5;++b){auto& smoother=bandSmoothers[static_cast<size_t>(b)];const auto& p=bandParameterPointers[static_cast<size_t>(b)];smoother.reset(sampleRate,.02);smoother.threshold.setCurrentAndTargetValue(finiteParameter(p.threshold,-18.0f));smoother.ratio.setCurrentAndTargetValue(finiteParameter(p.ratio,2.0f));smoother.attack.setCurrentAndTargetValue(finiteParameter(p.attack,20.0f));smoother.release.setCurrentAndTargetValue(finiteParameter(p.release,150.0f));smoother.knee.setCurrentAndTargetValue(finiteParameter(p.knee,6.0f));smoother.makeup.setCurrentAndTargetValue(finiteParameter(p.makeup,0.0f));smoother.mix.setCurrentAndTargetValue(finiteParameter(p.mix,100.0f)*.01f);const bool sidechainEnabled=finiteParameter(p.sidechainOn,0.0f)>=.5f;smoother.sidechainPole.setCurrentAndTargetValue(force::sidechainHighPassPole(static_cast<float>(sampleRate),std::max(20.0f,finiteParameter(p.sidechainHp,20.0f))));smoother.sidechainMix.setCurrentAndTargetValue(sidechainEnabled?1.0f:0.0f);smoother.compression.setCurrentAndTargetValue(finiteParameter(p.enabled,0.0f)>=.5f&&finiteParameter(p.bypass,0.0f)<.5f?1.0f:0.0f);smoother.audibility.setCurrentAndTargetValue(finiteParameter(p.mute,0.0f)<.5f?1.0f:0.0f);}configuredCrossoverHz.fill(-1.0f);oversampler2x.reset();oversampler4x.reset();configuredCrossoverOrder=-1;configuredSplitCount=0;analysisWritePosition=0;analysisPublishedSamples.store(0,std::memory_order_relaxed);inputMeter.store(0.0f,std::memory_order_relaxed);outputMeter.store(0.0f,std::memory_order_relaxed);for(auto& x:bandInputMeters)x.store(0.0f,std::memory_order_relaxed);for(auto& x:bandOutputMeters)x.store(0.0f,std::memory_order_relaxed);for(auto& x:reductionMeters)x.store(0.0f,std::memory_order_relaxed);for(auto& x:analysisInputLeftSamples)x.store(0.0f,std::memory_order_relaxed);for(auto& x:analysisInputRightSamples)x.store(0.0f,std::memory_order_relaxed);for(auto& x:analysisOutputLeftSamples)x.store(0.0f,std::memory_order_relaxed);for(auto& x:analysisOutputRightSamples)x.store(0.0f,std::memory_order_relaxed);for(auto& channel:crossovers)for(auto& x:channel)x.reset();for(auto& band:compressors)for(auto& c:band)c.reset();}
void ForceMultiCompressorAudioProcessor::releaseResources(){}
void ForceMultiCompressorAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){
    juce::ScopedNoDenormals noDenormals;(void)midi;
    const int channels=std::min(2,buffer.getNumChannels()),hostSamples=buffer.getNumSamples();if(channels==0)return;
    constexpr float maximumSafeInputSample=1.0e20f;
    for(int channel=0;channel<channels;++channel){
        auto* input=buffer.getWritePointer(channel);
        for(int sample=0;sample<hostSamples;++sample)
            input[sample]=std::isfinite(input[sample])?std::clamp(input[sample],-maximumSafeInputSample,maximumSafeInputSample):0.0f;
    }
    const int requestedOversampling=std::clamp(static_cast<int>(finiteParameter(masterParameterPointers.oversampling,0.0f)),0,2);
    const int oversamplingFactor=requestedOversampling==0?1:requestedOversampling==1?2:4;
    if(requestedOversampling!=activeOversamplingChoice){
        activeOversamplingChoice=requestedOversampling;sampleRate=hostSampleRate*oversamplingFactor;
        if(requestedOversampling==1)oversampler2x.reset();if(requestedOversampling==2)oversampler4x.reset();
        for(auto& channel:crossovers)for(auto& filter:channel)filter.reset();
        for(auto& band:compressors)for(auto& compressor:band)compressor.reset();
        configuredCrossoverHz.fill(-1.0f);configuredCrossoverOrder=-1;configuredSplitCount=0;
        extraOversamplingDelaySamples=fixedOversamplingLatencySamples-oversamplingLatencySamples[static_cast<size_t>(requestedOversampling)];
        for(auto& channel:oversamplingDelayBuffer)channel.fill(0.0f);
        oversamplingDelayWrite=0;
        inputGain.reset(sampleRate,.02);outputGain.reset(sampleRate,.02);wet.reset(sampleRate,.02);
        inputGain.setCurrentAndTargetValue(std::pow(10.0f,finiteParameter(masterParameterPointers.input,0.0f)/20.0f));outputGain.setCurrentAndTargetValue(std::pow(10.0f,finiteParameter(masterParameterPointers.output,0.0f)/20.0f));wet.setCurrentAndTargetValue(finiteParameter(masterParameterPointers.wet,100.0f)*.01f);
        stereoLinkSmoother.reset(sampleRate,.02);stereoLinkSmoother.setCurrentAndTargetValue(finiteParameter(masterParameterPointers.stereoLink,100.0f)*.01f);
        masterBypassSmoother.reset(sampleRate,.02);masterBypassSmoother.setCurrentAndTargetValue(finiteParameter(masterParameterPointers.bypass,0.0f)>=.5f?1.0f:0.0f);
        for(int b=0;b<5;++b){auto& smoother=bandSmoothers[static_cast<size_t>(b)];const auto& p=bandParameterPointers[static_cast<size_t>(b)];smoother.reset(sampleRate,.02);smoother.threshold.setCurrentAndTargetValue(finiteParameter(p.threshold,-18.0f));smoother.ratio.setCurrentAndTargetValue(finiteParameter(p.ratio,2.0f));smoother.attack.setCurrentAndTargetValue(finiteParameter(p.attack,20.0f));smoother.release.setCurrentAndTargetValue(finiteParameter(p.release,150.0f));smoother.knee.setCurrentAndTargetValue(finiteParameter(p.knee,6.0f));smoother.makeup.setCurrentAndTargetValue(finiteParameter(p.makeup,0.0f));smoother.mix.setCurrentAndTargetValue(finiteParameter(p.mix,100.0f)*.01f);const bool sidechainEnabled=finiteParameter(p.sidechainOn,0.0f)>=.5f;smoother.sidechainPole.setCurrentAndTargetValue(force::sidechainHighPassPole(static_cast<float>(sampleRate),std::max(20.0f,finiteParameter(p.sidechainHp,20.0f))));smoother.sidechainMix.setCurrentAndTargetValue(sidechainEnabled?1.0f:0.0f);smoother.compression.setCurrentAndTargetValue(finiteParameter(p.enabled,0.0f)>=.5f&&finiteParameter(p.bypass,0.0f)<.5f?1.0f:0.0f);smoother.audibility.setCurrentAndTargetValue(finiteParameter(p.mute,0.0f)<.5f?1.0f:0.0f);}
    }
    juce::dsp::AudioBlock<float> hostBlock(buffer);
    juce::dsp::AudioBlock<float> processingBlock(hostBlock);
    if(requestedOversampling==1){juce::dsp::AudioBlock<const float> inputBlock(buffer);processingBlock=oversampler2x.processSamplesUp(inputBlock);}
    else if(requestedOversampling==2){juce::dsp::AudioBlock<const float> inputBlock(buffer);processingBlock=oversampler4x.processSamplesUp(inputBlock);}
    const int samples=static_cast<int>(processingBlock.getNumSamples());
    std::array<float*,2> channelData{};for(int ch=0;ch<channels;++ch)channelData[static_cast<size_t>(ch)]=processingBlock.getChannelPointer(static_cast<size_t>(ch));
    for(int ch=channels;ch<buffer.getNumChannels();++ch)buffer.clear(ch,0,hostSamples);
    const int bandCount=std::clamp(static_cast<int>(finiteParameter(masterParameterPointers.bands,1.0f))+3,3,5);
    const int splitCount=bandCount-1;const float linkTarget=static_cast<int>(finiteParameter(masterParameterPointers.channelMode,0.0f))==1?0.0f:finiteParameter(masterParameterPointers.stereoLink,100.0f)*.01f;stereoLinkSmoother.setTargetValue(linkTarget);masterBypassSmoother.setTargetValue(finiteParameter(masterParameterPointers.bypass,0.0f)>=.5f?1.0f:0.0f);const int splitOrder=static_cast<int>(finiteParameter(masterParameterPointers.slope,1.0f))+1;
    std::array<float,4> requestedCrossovers{};for(int s=0;s<4;++s)requestedCrossovers[static_cast<size_t>(s)]=finiteParameter(masterParameterPointers.crossovers[static_cast<size_t>(s)],120.0f);const auto effectiveCrossovers=force::constrainCrossovers(requestedCrossovers,splitCount);
    const int previousBandCount=configuredSplitCount+1;if(splitCount>configuredSplitCount){for(int s=configuredSplitCount;s<splitCount;++s)for(int ch=0;ch<channels;++ch)crossovers[static_cast<size_t>(s)][static_cast<size_t>(ch)].reset();}if(bandCount>previousBandCount)for(int b=previousBandCount;b<bandCount;++b)for(int ch=0;ch<channels;++ch)compressors[static_cast<size_t>(b)][static_cast<size_t>(ch)].reset();configuredSplitCount=splitCount;
    for(int s=0;s<splitCount;++s){const float frequency=effectiveCrossovers[static_cast<size_t>(s)];if(configuredCrossoverOrder!=splitOrder||configuredCrossoverHz[static_cast<size_t>(s)]!=frequency){for(int ch=0;ch<channels;++ch)crossovers[s][ch].set(frequency,sampleRate,splitOrder);configuredCrossoverHz[static_cast<size_t>(s)]=frequency;}}
    configuredCrossoverOrder=splitOrder;
    static constexpr force::Circuit circuits[]={force::Circuit::clean,force::Circuit::vca,force::Circuit::fet,force::Circuit::opto,force::Circuit::variMu,force::Circuit::adaptive};
    bool anySolo=false;for(int b=0;b<bandCount;++b)anySolo|=bandParameterPointers[static_cast<size_t>(b)].solo->load(std::memory_order_relaxed)>=.5f;std::array<int,5> circuitIndices{};for(int b=0;b<5;++b){const auto& p=bandParameterPointers[static_cast<size_t>(b)];auto& smoother=bandSmoothers[static_cast<size_t>(b)];smoother.threshold.setTargetValue(finiteParameter(p.threshold,-18.0f));smoother.ratio.setTargetValue(finiteParameter(p.ratio,2.0f));smoother.attack.setTargetValue(finiteParameter(p.attack,20.0f));smoother.release.setTargetValue(finiteParameter(p.release,150.0f));smoother.knee.setTargetValue(finiteParameter(p.knee,6.0f));smoother.makeup.setTargetValue(finiteParameter(p.makeup,0.0f));smoother.mix.setTargetValue(finiteParameter(p.mix,100.0f)*.01f);const bool sidechainEnabled=finiteParameter(p.sidechainOn,0.0f)>=.5f;smoother.sidechainPole.setTargetValue(force::sidechainHighPassPole(static_cast<float>(sampleRate),std::max(20.0f,finiteParameter(p.sidechainHp,20.0f))));smoother.sidechainMix.setTargetValue(sidechainEnabled?1.0f:0.0f);smoother.compression.setTargetValue(finiteParameter(p.enabled,0.0f)>=.5f&&finiteParameter(p.bypass,0.0f)<.5f?1.0f:0.0f);const bool audible=finiteParameter(p.mute,0.0f)<.5f&&(!anySolo||finiteParameter(p.solo,0.0f)>=.5f);smoother.audibility.setTargetValue(audible?1.0f:0.0f);circuitIndices[static_cast<size_t>(b)]=static_cast<int>(finiteParameter(p.circuit,0.0f));}
    float inPeak=0,outPeak=0;std::array<float,5> reduction{},bandInputPeak{},bandOutputPeak{};const auto analysisStart=analysisWritePosition;const bool masterBypass=finiteParameter(masterParameterPointers.bypass,0.0f)>=.5f;
    const float inTarget=std::pow(10.0f,finiteParameter(masterParameterPointers.input,0.0f)/20.0f),outTarget=std::pow(10.0f,finiteParameter(masterParameterPointers.output,0.0f)/20.0f),wetTarget=finiteParameter(masterParameterPointers.wet,100.0f)*.01f;
    inputGain.setTargetValue(inTarget);outputGain.setTargetValue(outTarget);wet.setTargetValue(wetTarget);
    const bool midSide=static_cast<int>(finiteParameter(masterParameterPointers.channelMode,0.0f))==2;
    for(int n=0;n<samples;++n){
        float dry[2]={force::finiteSample(channelData[0][n]),channels>1?force::finiteSample(channelData[1][n]):0.0f};inPeak=std::max(inPeak,std::max(std::abs(dry[0]),std::abs(dry[1])));
        const float inputLevel=inputGain.getNextValue();
        const auto gainedInput=force::safeGainAndEncode(dry[0],dry[1],inputLevel,midSide&&channels>1);
        float x[2]={gainedInput[0],gainedInput[1]};
        float bands[5][2]{};
        for(int ch=0;ch<channels;++ch){float remainder=x[ch];for(int s=0;s<splitCount;++s){float low=0,high=0;crossovers[s][ch].process(remainder,low,high);bands[s][ch]=low;remainder=high;}bands[bandCount-1][ch]=remainder;}
        double summed[2]{};
        const float link=stereoLinkSmoother.getNextValue();
        for(int b=0;b<bandCount;++b){const auto circuit=circuits[std::clamp(circuitIndices[static_cast<size_t>(b)],0,5)];auto& smoother=bandSmoothers[static_cast<size_t>(b)];const float threshold=smoother.threshold.getNextValue(),ratio=std::max(1.0f,smoother.ratio.getNextValue()),attack=smoother.attack.getNextValue(),release=smoother.release.getNextValue(),knee=smoother.knee.getNextValue(),makeup=smoother.makeup.getNextValue(),mix=smoother.mix.getNextValue(),sidechainPole=smoother.sidechainPole.getNextValue(),sidechainMix=smoother.sidechainMix.getNextValue(),compression=smoother.compression.getNextValue(),audibility=smoother.audibility.getNextValue();float detectorLevels[2]{};for(int ch=0;ch<channels;++ch)detectorLevels[ch]=std::abs(compressors[b][ch].filterSidechainWithCoefficient(bands[b][ch],sidechainPole,sidechainMix));const float detector=std::max(detectorLevels[0],detectorLevels[1]);
            if(channels>1&&link>=.999f){
                auto& shared=compressors[b][0];
                const float linkedGain=shared.process(1.0f,detector,static_cast<float>(sampleRate),threshold,ratio,attack,release,knee,makeup,mix,circuit);
                compressors[b][1].copyGainStateFrom(shared);
                for(int ch=0;ch<channels;++ch){
                    const float local=std::abs(bands[b][ch]);bandInputPeak[static_cast<size_t>(b)]=std::max(bandInputPeak[static_cast<size_t>(b)],local);
                    const float compressed=bands[b][ch]*linkedGain;
                    const float processed=bands[b][ch]+(compressed-bands[b][ch])*compression;
                    if(audibility>0.0001f){summed[ch]+=processed*audibility;bandOutputPeak[static_cast<size_t>(b)]=std::max(bandOutputPeak[static_cast<size_t>(b)],std::abs(processed));}
                }
            }else{
                for(int ch=0;ch<channels;++ch){
                    const float local=std::abs(bands[b][ch]);bandInputPeak[static_cast<size_t>(b)]=std::max(bandInputPeak[static_cast<size_t>(b)],local);
                    const float linked=detectorLevels[ch]*(1.0f-link)+detector*link;
                    const float compressed=compressors[b][ch].process(bands[b][ch],linked,static_cast<float>(sampleRate),threshold,ratio,attack,release,knee,makeup,mix,circuit);
                    const float processed=bands[b][ch]+(compressed-bands[b][ch])*compression;
                    if(audibility>0.0001f){summed[ch]+=processed*audibility;bandOutputPeak[static_cast<size_t>(b)]=std::max(bandOutputPeak[static_cast<size_t>(b)],std::abs(processed));}
                }
            }
            for(int ch=0;ch<channels;++ch)reduction[b]=std::max(reduction[b],compressors[b][ch].gainReductionDb*compression);
        }
        if(midSide&&channels>1){const double m=summed[0],s=summed[1];summed[0]=(m+s)*.70710678;summed[1]=(m-s)*.70710678;}
        const float amount=wet.getNextValue(),gain=outputGain.getNextValue(),masterBypass=masterBypassSmoother.getNextValue();float analysisOutputLeft=0.0f,analysisOutputRight=0.0f;for(int ch=0;ch<channels;++ch){const float y=force::mixAudioOutput(dry[ch],summed[ch],amount,gain,masterBypass);channelData[static_cast<size_t>(ch)][n]=y;outPeak=std::max(outPeak,std::abs(y));if(ch==0)analysisOutputLeft=y;else analysisOutputRight=y;}if(channels==1)analysisOutputRight=analysisOutputLeft;if((n+1)%oversamplingFactor==0){const auto analysisIndex=static_cast<size_t>((analysisStart+static_cast<std::uint64_t>(n/oversamplingFactor))&(analysisFrameSize-1));analysisInputLeftSamples[analysisIndex].store(dry[0],std::memory_order_relaxed);analysisInputRightSamples[analysisIndex].store(channels>1?dry[1]:dry[0],std::memory_order_relaxed);}
    }
    if(requestedOversampling==1)oversampler2x.processSamplesDown(hostBlock);else if(requestedOversampling==2)oversampler4x.processSamplesDown(hostBlock);
    for(int sample=0;sample<hostSamples;++sample){
        const size_t writeIndex=oversamplingDelayWrite;
        size_t readIndex=writeIndex;
        if(extraOversamplingDelaySamples>0)readIndex=(writeIndex+oversamplingDelayCapacity-static_cast<size_t>(extraOversamplingDelaySamples))%oversamplingDelayCapacity;
        for(int channel=0;channel<channels;++channel){
            auto& delay=oversamplingDelayBuffer[static_cast<size_t>(channel)];
            const float current=buffer.getSample(channel,sample);
            delay[writeIndex]=current;
            if(extraOversamplingDelaySamples>0)buffer.setSample(channel,sample,delay[readIndex]);
        }
        const auto analysisIndex=static_cast<size_t>((analysisStart+static_cast<std::uint64_t>(sample))&(analysisFrameSize-1));
        const float outputLeft=buffer.getSample(0,sample);
        const float outputRight=channels>1?buffer.getSample(1,sample):outputLeft;
        analysisOutputLeftSamples[analysisIndex].store(outputLeft,std::memory_order_relaxed);
        analysisOutputRightSamples[analysisIndex].store(outputRight,std::memory_order_relaxed);
        oversamplingDelayWrite=(writeIndex+1)%oversamplingDelayCapacity;
    }
    analysisWritePosition+=static_cast<std::uint64_t>(hostSamples);analysisPublishedSamples.store(analysisWritePosition,std::memory_order_release);auto accumulatePeak=[](std::atomic<float>& meter,float peak){float current=meter.load(std::memory_order_relaxed);while(current<peak&&!meter.compare_exchange_weak(current,peak,std::memory_order_relaxed,std::memory_order_relaxed)){}};accumulatePeak(inputMeter,inPeak);accumulatePeak(outputMeter,outPeak);for(int b=0;b<5;++b){const auto index=static_cast<size_t>(b);accumulatePeak(bandInputMeters[index],bandInputPeak[index]);accumulatePeak(bandOutputMeters[index],bandOutputPeak[index]);accumulatePeak(reductionMeters[index],reduction[index]);}
}

bool ForceMultiCompressorAudioProcessor::copyRecentAnalysisBlock(float* inputLeft,float* inputRight,float* outputLeft,float* outputRight,int numSamples) const noexcept{
    if(inputLeft==nullptr||inputRight==nullptr||outputLeft==nullptr||outputRight==nullptr||numSamples!=analysisFrameSize)return false;
    const auto end=analysisPublishedSamples.load(std::memory_order_acquire);
    if(end<static_cast<std::uint64_t>(analysisFrameSize))return false;
    const auto start=end-static_cast<std::uint64_t>(analysisFrameSize);
    for(int i=0;i<analysisFrameSize;++i){const auto index=static_cast<size_t>((start+static_cast<std::uint64_t>(i))&(analysisFrameSize-1));inputLeft[i]=analysisInputLeftSamples[index].load(std::memory_order_relaxed);inputRight[i]=analysisInputRightSamples[index].load(std::memory_order_relaxed);outputLeft[i]=analysisOutputLeftSamples[index].load(std::memory_order_relaxed);outputRight[i]=analysisOutputRightSamples[index].load(std::memory_order_relaxed);}
    return true;
}

void ForceMultiCompressorAudioProcessor::applyPreset(int index){
    const int presetIndex=std::clamp(index,0,99);
    const auto preset=force::factoryPresetSettings(presetIndex);
    setParameter("bands",static_cast<float>(preset.bandsChoice));
    setParameter("slope",static_cast<float>(preset.slopeChoice));
    for(int crossover=0;crossover<4;++crossover)setParameter(crossId(crossover),preset.crossovers[static_cast<size_t>(crossover)]);
    setParameter("stereoLink",preset.stereoLink);setParameter("wet",preset.wet);
    for(int band=0;band<5;++band){
        const auto prefix=bandPrefix(band);
        const auto& settings=preset.bands[static_cast<size_t>(band)];
        setParameter(prefix+"enabled",1.0f);setParameter(prefix+"solo",0.0f);setParameter(prefix+"mute",0.0f);setParameter(prefix+"bypass",0.0f);
        setParameter(prefix+"threshold",settings.threshold);setParameter(prefix+"ratio",settings.ratio);setParameter(prefix+"attack",settings.attack);setParameter(prefix+"release",settings.release);
        setParameter(prefix+"knee",settings.knee);setParameter(prefix+"makeup",settings.makeup);setParameter(prefix+"mix",settings.mix);setParameter(prefix+"circuit",static_cast<float>(settings.circuit));
        setParameter(prefix+"scHPOn",settings.sidechainEnabled?1.0f:0.0f);setParameter(prefix+"scHP",settings.sidechainHz);
    }
    currentProgram.store(presetIndex,std::memory_order_relaxed);
    factoryPresetSelected.store(true,std::memory_order_relaxed);
}
void ForceMultiCompressorAudioProcessor::setCurrentProgram(int index){applyPreset(std::clamp(index,0,99));}
const juce::String ForceMultiCompressorAudioProcessor::getProgramName(int index){const auto names=force::factoryPresetNames();return names[static_cast<size_t>(std::clamp(index,0,99))];}
void ForceMultiCompressorAudioProcessor::getStateInformation(juce::MemoryBlock& dest){auto savedState=state.copyState();savedState.setProperty("currentProgram",currentProgram.load(std::memory_order_relaxed),nullptr);savedState.setProperty("factoryPresetSelected",factoryPresetSelected.load(std::memory_order_relaxed),nullptr);if(auto xml=savedState.createXml())copyXmlToBinary(*xml,dest);}
void ForceMultiCompressorAudioProcessor::setStateInformation(const void* data,int size){if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName(state.state.getType())){state.replaceState(juce::ValueTree::fromXml(*xml));const int restoredProgram=std::clamp(static_cast<int>(state.state.getProperty("currentProgram",0)),0,99);currentProgram.store(restoredProgram,std::memory_order_relaxed);const bool hasSelection=state.state.hasProperty("factoryPresetSelected")?static_cast<bool>(state.state.getProperty("factoryPresetSelected")):restoredProgram>0;factoryPresetSelected.store(hasSelection,std::memory_order_relaxed);}}
juce::AudioProcessorEditor* ForceMultiCompressorAudioProcessor::createEditor(){return new ForceMultiCompressorAudioProcessorEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ForceMultiCompressorAudioProcessor();}
