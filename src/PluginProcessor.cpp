#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"

using APVTS=ForceMultiCompressorAudioProcessor::APVTS;
namespace {
juce::String bandPrefix(int index){return "band"+juce::String(index+1)+"_";}
juce::String crossId(int index){return "cross"+juce::String(index+1);}
constexpr float crossDefaults[]={120.0f,1000.0f,5000.0f,10000.0f};
}

juce::String ForceMultiCompressorAudioProcessor::bandId(int band,const char* name){return bandPrefix(band)+name;}
APVTS::ParameterLayout ForceMultiCompressorAudioProcessor::createParameterLayout(){
    APVTS::ParameterLayout p;
    auto addFloat=[&](juce::String id,juce::String name,float lo,float hi,float step,float def){p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,juce::NormalisableRange<float>(lo,hi,step),def));};
    auto addChoice=[&](juce::String id,juce::String name,juce::StringArray choices,int def){p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id,1},name,choices,def));};
    auto addBool=[&](juce::String id,juce::String name,bool def){p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id,1},name,def));};
    addFloat("input","Input",-24,24,.1f,0);addFloat("output","Output",-24,24,.1f,0);addFloat("wet","Dry Wet",0,100,.1f,100);addFloat("stereoLink","Stereo Link",0,100,.1f,100);
    addChoice("channelMode","Channel Mode",{"Stereo","Dual Mono","Mid / Side"},0);addChoice("oversampling","Oversampling",{"1x"},0);addChoice("bands","Bands",{"3","4","5"},1);addChoice("slope","Slope",{"12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct"},1);addChoice("circuit","Circuit",{"Clean Digital","Vintage VCA","FET","Opto","Vari-Mu","Adaptive"},0);addChoice("scope","Scope",{"Global","Band 1","Band 2","Band 3","Band 4","Band 5"},0);addBool("bypass","Bypass",false);
    for(int i=0;i<4;++i)addFloat(crossId(i),"Crossover "+juce::String(i+1),20,20000,1,crossDefaults[i]);
    for(int i=0;i<5;++i){const auto b=bandPrefix(i);const auto n=juce::String(i+1)+" ";addBool(b+"enabled",n+"Enabled",true);addBool(b+"solo",n+"Solo",false);addBool(b+"mute",n+"Mute",false);addBool(b+"bypass",n+"Bypass",false);addBool(b+"scHPOn",n+"Sidechain HP enabled",false);addChoice(b+"circuit",n+"Circuit",{"Clean Digital","Vintage VCA","FET","Opto","Vari-Mu","Adaptive"},0);addFloat(b+"threshold",n+"Threshold",-60,0,.1f,-18);addFloat(b+"ratio",n+"Ratio",1,20,.1f,2);addFloat(b+"attack",n+"Attack",.1f,200,.1f,20);addFloat(b+"release",n+"Release",5,1000,1,150);addFloat(b+"knee",n+"Knee",0,24,.1f,6);addFloat(b+"makeup",n+"Makeup",-24,24,.1f,0);addFloat(b+"mix",n+"Mix",0,100,.1f,100);addFloat(b+"scHP",n+"Sidechain HP",20,1000,1,20);}
    return p;
}

ForceMultiCompressorAudioProcessor::ForceMultiCompressorAudioProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),state(*this,nullptr,"FORCE_STATE",createParameterLayout()){}
bool ForceMultiCompressorAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {const auto in=layouts.getMainInputChannelSet(),out=layouts.getMainOutputChannelSet();return in==out&&(in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo());}
float ForceMultiCompressorAudioProcessor::value(const juce::String& id) const noexcept {if(auto* p=state.getRawParameterValue(id))return p->load(std::memory_order_relaxed);return 0.0f;}
bool ForceMultiCompressorAudioProcessor::enabled(const juce::String& id) const noexcept{return value(id)>=.5f;}
void ForceMultiCompressorAudioProcessor::setParameter(const juce::String& id,float v){if(auto* p=state.getParameter(id))p->setValueNotifyingHost(p->convertTo0to1(v));}
void ForceMultiCompressorAudioProcessor::prepareToPlay(double sr,int maxBlock){sampleRate=sr;dryBuffer.setSize(2,maxBlock);inputGain.reset(sr,.02);outputGain.reset(sr,.02);wet.reset(sr,.02);inputGain.setCurrentAndTargetValue(1);outputGain.setCurrentAndTargetValue(1);wet.setCurrentAndTargetValue(1);configuredCrossoverHz.fill(-1.0f);configuredCrossoverOrder=-1;for(auto& channel:crossovers)for(auto& x:channel)x.reset();for(auto& band:compressors)for(auto& c:band)c.reset();}
void ForceMultiCompressorAudioProcessor::releaseResources(){dryBuffer.setSize(0,0);}
void ForceMultiCompressorAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){
    juce::ScopedNoDenormals noDenormals;(void)midi;
    const int channels=std::min(2,buffer.getNumChannels()),samples=buffer.getNumSamples();if(channels==0)return;
    if(dryBuffer.getNumSamples()<samples)dryBuffer.setSize(2,samples,false,false,true);
    for(int ch=0;ch<channels;++ch)dryBuffer.copyFrom(ch,0,buffer,ch,0,samples);
    for(int ch=channels;ch<buffer.getNumChannels();++ch)buffer.clear(ch,0,samples);
    const int bandCount=std::clamp(static_cast<int>(value("bands"))+3,3,5);
    const int splitCount=bandCount-1;const float link=static_cast<int>(value("channelMode"))==1?0.0f:value("stereoLink")*.01f;const int splitOrder=static_cast<int>(value("slope"))+1;
    for(int s=0;s<splitCount;++s){const float frequency=value(crossId(s));if(configuredCrossoverOrder!=splitOrder||configuredCrossoverHz[static_cast<size_t>(s)]!=frequency){for(int ch=0;ch<channels;++ch)crossovers[s][ch].set(frequency,sampleRate,splitOrder);configuredCrossoverHz[static_cast<size_t>(s)]=frequency;}}
    configuredCrossoverOrder=splitOrder;
    const auto globalCircuit=static_cast<int>(value("circuit"));
    static constexpr force::Circuit circuits[]={force::Circuit::clean,force::Circuit::vca,force::Circuit::fet,force::Circuit::opto,force::Circuit::variMu,force::Circuit::adaptive};
    bool anySolo=false;for(int b=0;b<bandCount;++b)anySolo|=enabled(bandId(b,"solo"));
    float inPeak=0,outPeak=0;std::array<float,5> reduction{};
    const float inTarget=std::pow(10.0f,value("input")/20.0f),outTarget=std::pow(10.0f,value("output")/20.0f),wetTarget=value("wet")*.01f;
    inputGain.setTargetValue(inTarget);outputGain.setTargetValue(outTarget);wet.setTargetValue(wetTarget);
    const bool midSide=static_cast<int>(value("channelMode"))==2;
    for(int n=0;n<samples;++n){
        float dry[2]={buffer.getSample(0,n),channels>1?buffer.getSample(1,n):0.0f};inPeak=std::max(inPeak,std::max(std::abs(dry[0]),std::abs(dry[1])));
        const float inputLevel=inputGain.getNextValue();
        float x[2]={dry[0]*inputLevel,dry[1]*inputLevel};
        if(midSide&&channels>1){const float l=x[0],r=x[1];x[0]=(l+r)*.70710678f;x[1]=(l-r)*.70710678f;}
        float bands[5][2]{};
        for(int ch=0;ch<channels;++ch){float remainder=x[ch];for(int s=0;s<splitCount;++s){float low=0,high=0;crossovers[s][ch].process(remainder,low,high);bands[s][ch]=low;remainder=high;}bands[bandCount-1][ch]=remainder;}
        float summed[2]{};
        for(int b=0;b<bandCount;++b){const auto prefix=bandPrefix(b);const bool muted=enabled(prefix+"mute"),byp=enabled(prefix+"bypass"),soloed=enabled(prefix+"solo");const bool audible=!muted&&(!anySolo||soloed);const int circuitIndex=static_cast<int>(value(prefix+"circuit"));const auto circuit=circuits[std::clamp(circuitIndex,0,5)];const float threshold=value(prefix+"threshold"),ratio=std::max(1.0f,value(prefix+"ratio")),attack=value(prefix+"attack"),release=value(prefix+"release"),knee=value(prefix+"knee"),makeup=value(prefix+"makeup"),mix=value(prefix+"mix")*.01f,hp=enabled(prefix+"scHPOn")?value(prefix+"scHP"):0.0f;float detector=std::max(std::abs(bands[b][0]),std::abs(bands[b][1]));
            for(int ch=0;ch<channels;++ch){const float local=std::abs(bands[b][ch]);const float linked=local*(1.0f-link)+detector*link;const float processed=byp||!enabled(prefix+"enabled")?bands[b][ch]:compressors[b][ch].process(bands[b][ch],linked,sampleRate,threshold,ratio,attack,release,knee,makeup,mix,hp,circuit);if(audible)summed[ch]+=processed;}
            reduction[b]=std::max(reduction[b],compressors[b][0].gainReductionDb);
        }
        if(midSide&&channels>1){const float m=summed[0],s=summed[1];summed[0]=(m+s)*.70710678f;summed[1]=(m-s)*.70710678f;}
        const float amount=wet.getNextValue(),gain=outputGain.getNextValue();for(int ch=0;ch<channels;++ch){const float y=(dry[ch]*(1.0f-amount)+summed[ch]*amount)*gain;buffer.setSample(ch,n,y);outPeak=std::max(outPeak,std::abs(y));}
    }
    inputMeter.store(inPeak,std::memory_order_relaxed);outputMeter.store(outPeak,std::memory_order_relaxed);for(int b=0;b<5;++b)reductionMeters[static_cast<size_t>(b)].store(reduction[static_cast<size_t>(b)],std::memory_order_relaxed);
    (void)globalCircuit;
    if(enabled("bypass"))for(int ch=0;ch<channels;++ch)buffer.copyFrom(ch,0,dryBuffer,ch,0,samples);
}

void ForceMultiCompressorAudioProcessor::applyPreset(int index){
    const float variation=static_cast<float>((index*13)%31)/10.0f;const int circuit=(index/10)%6;
    setParameter("circuit",static_cast<float>(circuit));setParameter("bands",index%3==0?1.0f:index%3==1?0.0f:2.0f);
    for(int b=0;b<5;++b){auto p=bandPrefix(b);setParameter(p+"threshold",-18.0f-variation);setParameter(p+"ratio",2.0f+static_cast<float>((index+b)%6));setParameter(p+"attack",5.0f+static_cast<float>((index*3+b*7)%45));setParameter(p+"release",80.0f+static_cast<float>((index*17+b*29)%300));setParameter(p+"knee",(index%2)?6.0f:3.0f);setParameter(p+"makeup",variation*.35f);setParameter(p+"mix",100.0f);setParameter(p+"circuit",static_cast<float>(circuit));}
    currentProgram=index;
}
void ForceMultiCompressorAudioProcessor::setCurrentProgram(int index){applyPreset(std::clamp(index,0,99));}
const juce::String ForceMultiCompressorAudioProcessor::getProgramName(int index){const auto names=force::factoryPresetNames();return names[static_cast<size_t>(std::clamp(index,0,99))];}
void ForceMultiCompressorAudioProcessor::getStateInformation(juce::MemoryBlock& dest){auto xml=state.copyState().createXml();copyXmlToBinary(*xml,dest);}
void ForceMultiCompressorAudioProcessor::setStateInformation(const void* data,int size){if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName(state.state.getType()))state.replaceState(juce::ValueTree::fromXml(*xml));}
juce::AudioProcessorEditor* ForceMultiCompressorAudioProcessor::createEditor(){return new ForceMultiCompressorAudioProcessorEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ForceMultiCompressorAudioProcessor();}
