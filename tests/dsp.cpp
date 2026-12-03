#include "Dynamics.h"
#include "FactoryPresets.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <string>

int main(){
    const auto factoryNames=force::factoryPresetNames();
    std::set<std::string> uniqueFactoryNames;
    for(const auto& name:factoryNames){
        const auto text=name.toStdString();
        if(text.empty()||text.find(" — ")==std::string::npos||!uniqueFactoryNames.insert(text).second){std::cerr<<"Factory preset names are missing or duplicated\\n";return 20;}
    }
    if(factoryNames.size()!=100||uniqueFactoryNames.size()!=100){std::cerr<<"Factory preset bank does not contain 100 unique programs\\n";return 20;}
    std::set<std::array<double,64>> uniquePresetSettings;
    for(int index=0;index<100;++index){
        const auto preset=force::factoryPresetSettings(index);
        std::array<double,64> signature{};
        size_t cursor=0;
        signature[cursor++]=preset.bandsChoice;signature[cursor++]=preset.slopeChoice;
        for(float crossover:preset.crossovers){signature[cursor++]=crossover;if(!std::isfinite(crossover)||crossover<20.0f||crossover>20000.0f){std::cerr<<"Factory crossover is outside its valid range\\n";return 21;}}
        signature[cursor++]=preset.stereoLink;signature[cursor++]=preset.wet;
        for(const auto& band:preset.bands){
            for(float value:{band.threshold,band.ratio,band.attack,band.release,band.knee,band.makeup,band.mix,static_cast<float>(band.circuit),band.sidechainEnabled?1.0f:0.0f,band.sidechainHz})signature[cursor++]=value;
            if(band.threshold<-60.0f||band.threshold>0.0f||band.ratio<1.0f||band.ratio>20.0f||band.attack<.1f||band.attack>200.0f||band.release<5.0f||band.release>1000.0f||band.knee<0.0f||band.knee>24.0f||band.makeup<-24.0f||band.makeup>24.0f||band.mix<0.0f||band.mix>100.0f||band.circuit<0||band.circuit>5||band.sidechainHz<20.0f||band.sidechainHz>1000.0f){std::cerr<<"Factory preset parameter is outside its valid range\\n";return 21;}
        }
        if(!uniquePresetSettings.insert(signature).second){std::cerr<<"Two factory presets load identical settings at index "<<index<<"\\n";return 21;}
    }
    if(uniquePresetSettings.size()!=100){std::cerr<<"Factory preset bank does not contain 100 unique parameter sets\\n";return 21;}
    constexpr double sr=48000.0;
    for(int order=1;order<=4;++order){
        force::ComplementarySplit split;split.set(1000.0,sr,order);
        double in=0,out=0,lowPassEnergy=0,highPassEnergy=0;
        for(int n=0;n<sr*2;++n){
            const double frequency=n<sr?100.0:10000.0;
            const float x=0.5f*std::sin(2.0*3.141592653589793*frequency*n/sr);
            float l=0,h=0;split.process(x,l,h);
            if(n>sr/2){in+=x*x;out+=static_cast<double>(l+h)*(l+h);if(frequency==100.0)lowPassEnergy+=l*l;else highPassEnergy+=h*h;}
        }
        if(std::abs(10.0*std::log10(out/in))>0.001){std::cerr<<"Crossover order "<<order<<" does not reconstruct the input\n";return 1;}
        if(lowPassEnergy<=0||highPassEnergy<=0){std::cerr<<"Crossover order "<<order<<" lost a pass band\n";return 1;}
    }
    for(int sections=1;sections<=4;++sections){
        force::ComplementarySplit split;split.set(1000.0,sr,sections);
        double inputEnergy=0.0,lowEnergy=0.0;
        for(int n=0;n<sr/2;++n){
            const float input=.5f*std::sin(2.0*3.141592653589793*1000.0*n/sr);
            float low=0.0f,high=0.0f;split.process(input,low,high);
            if(n>=sr*.4){inputEnergy+=input*input;lowEnergy+=low*low;}
        }
        const double cornerGain=std::sqrt(lowEnergy/inputEnergy);
        if(std::abs(cornerGain-0.7071067811865476)>0.003){std::cerr<<"Butterworth crossover order "<<sections<<" missed its -3 dB corner: "<<cornerGain<<"\n";return 13;}
    }
    constexpr double crossoverTestRates[]={44100.0,48000.0,88200.0,96000.0,192000.0};
    constexpr double crossoverTestFrequencies[]={100.0,1000.0,8000.0};
    for(double rate:crossoverTestRates){
        for(double cutoff:crossoverTestFrequencies){
            for(int sections=1;sections<=4;++sections){
                force::ComplementarySplit split;split.set(cutoff,rate,sections);
                double inputEnergy=0.0,lowEnergy=0.0;
                for(int n=0;n<static_cast<int>(rate*.3);++n){
                    const float input=.5f*std::sin(2.0*3.141592653589793*cutoff*n/rate);
                    float low=0.0f,high=0.0f;split.process(input,low,high);
                    if(n>=static_cast<int>(rate*.2)){inputEnergy+=input*input;lowEnergy+=low*low;}
                }
                const double cornerGain=std::sqrt(lowEnergy/inputEnergy);
                if(std::abs(cornerGain-0.7071067811865476)>0.004){std::cerr<<"Butterworth cutoff mismatch at "<<rate<<" Hz, "<<cutoff<<" Hz, "<<sections<<" sections: "<<cornerGain<<"\\n";return 14;}
            }
        }
    }
    force::ComplementarySplit movingCrossover;
    movingCrossover.set(1200.0,sr,4);
    for(int n=0;n<512;++n){float low=0,high=0;movingCrossover.process(.5f*std::sin(2.0*3.141592653589793*440.0*n/sr),low,high);}
    movingCrossover.set(6000.0,sr,4);
    if(movingCrossover.low[0].rampRemaining<=0){std::cerr<<"Crossover frequency change was not smoothed\\n";return 18;}
    for(int n=0;n<sr*.025;++n){
        const float input=.5f*std::sin(2.0*3.141592653589793*440.0*n/sr);float low=0,high=0;
        movingCrossover.process(input,low,high);
        if(!std::isfinite(low)||!std::isfinite(high)||std::abs((low+high)-input)>1.0e-6f){std::cerr<<"Smoothed crossover failed to reconstruct audio\\n";return 18;}
    }
    if(movingCrossover.low[0].rampRemaining!=0){std::cerr<<"Crossover coefficient ramp did not complete\\n";return 18;}
    constexpr double crossoverAutomationRates[]={44100.0,48000.0,96000.0,192000.0};
    unsigned int crossoverAutomationState=0xC20550A7u;
    for(double rate:crossoverAutomationRates){
        for(int order=1;order<=4;++order){
            force::ComplementarySplit automated;
            automated.set(250.0,rate,order);
            for(int n=0;n<8192;++n){
                if((n&127)==0){
                    crossoverAutomationState=crossoverAutomationState*1664525u+1013904223u;
                    const double fraction=static_cast<double>(crossoverAutomationState>>8)*(1.0/16777215.0);
                    const double cutoff=20.0*std::pow(1000.0,fraction);
                    automated.set(cutoff,rate,order);
                }
                crossoverAutomationState=crossoverAutomationState*1664525u+1013904223u;
                const float noise=(static_cast<float>(crossoverAutomationState>>8)*(1.0f/16777215.0f)-.5f)*.2f;
                const float input=noise+.3f*std::sin(2.0*3.141592653589793*997.0*n/rate);
                float low=0.0f,high=0.0f;automated.process(input,low,high);
                if(!std::isfinite(low)||!std::isfinite(high)||std::abs((low+high)-input)>1.0e-6f){std::cerr<<"Automated crossover failed reconstruction at "<<rate<<" Hz, order "<<order<<"\\n";return 19;}
                for(int section=0;section<order;++section){
                    const auto& filter=automated.low[static_cast<size_t>(section)];
                    if(!std::isfinite(filter.z1)||!std::isfinite(filter.z2)||std::abs(filter.z1)>1.0e4||std::abs(filter.z2)>1.0e4||filter.a2<=-1.0||filter.a2>=1.0||1.0+filter.a1+filter.a2<=0.0||1.0-filter.a1+filter.a2<=0.0){std::cerr<<"Automated crossover filter became unstable at "<<rate<<" Hz, order "<<order<<"\\n";return 19;}
                }
            }
        }
    }
    for(int splitCount=2;splitCount<=4;++splitCount){
        const auto ordered=force::constrainCrossovers({8000.0f,100.0f,5000.0f,1000.0f},splitCount);
        const auto extreme=force::constrainCrossovers({20000.0f,20000.0f,20000.0f,20000.0f},splitCount);
        for(int i=0;i<splitCount;++i){
            for(const auto* values:{&ordered,&extreme}){
                const float frequency=(*values)[static_cast<size_t>(i)];
                if(frequency<20.0f||frequency>20000.0f){std::cerr<<"Crossover constraint exceeded the audio range\n";return 5;}
                if(i>0&&frequency<(*values)[static_cast<size_t>(i-1)]+std::max(1.0f,(*values)[static_cast<size_t>(i-1)]*.01f)){std::cerr<<"Crossover constraint left overlapping bands\n";return 5;}
            }
        }
    }
    unsigned int crossoverRandomState=0x51A7C0DEu;
    for(int test=0;test<20000;++test){
        std::array<float,4> requested{};
        for(auto& frequency:requested){crossoverRandomState=crossoverRandomState*1664525u+1013904223u;frequency=static_cast<float>(crossoverRandomState%4000001u)*.01f-5000.0f;}
        for(int splitCount=2;splitCount<=4;++splitCount){
            const auto constrained=force::constrainCrossovers(requested,splitCount);
            for(int i=0;i<splitCount;++i){
                const float frequency=constrained[static_cast<size_t>(i)];
                if(!std::isfinite(frequency)||frequency<20.0f||frequency>20000.0f){std::cerr<<"Random crossover request escaped the finite audio range\n";return 6;}
                if(i>0){const float minimumGap=std::max(1.0f,constrained[static_cast<size_t>(i-1)]*.01f);if(frequency+0.001f<constrained[static_cast<size_t>(i-1)]+minimumGap){std::cerr<<"Random crossover request produced overlapping bands\n";return 6;}}
            }
        }
    }
    const double invalidRate=std::numeric_limits<double>::quiet_NaN(),infiniteRate=std::numeric_limits<double>::infinity();
    if(force::safeSampleRate(invalidRate)!=48000.0||force::safeSampleRate(0.0)!=48000.0||force::safeSampleRate(infiniteRate)!=48000.0||force::safeSampleRate(44100.0)!=44100.0||force::safeSampleRate(1000000.0)!=768000.0){std::cerr<<"Sample-rate sanitization failed\\n";return 11;}
    const double doubleMax=std::numeric_limits<double>::max(),doubleInfinity=std::numeric_limits<double>::infinity(),doubleNaN=std::numeric_limits<double>::quiet_NaN();
    const float floatMax=std::numeric_limits<float>::max();
    if(force::safeAudioOutput(doubleMax)!=floatMax||force::safeAudioOutput(-doubleMax)!=-floatMax||force::safeAudioOutput(doubleInfinity)!=0.0f||force::safeAudioOutput(doubleNaN)!=0.0f||force::safeAudioOutput(1.25)!=1.25f){std::cerr<<"Final audio output limiting failed\\n";return 22;}
    const double extremeWet=static_cast<double>(floatMax)*5.0;
    if(force::mixAudioOutput(.25f,extremeWet,1.0f,1.0f,0.0f)!=floatMax||force::mixAudioOutput(-.25f,-extremeWet,1.0f,1.0f,0.0f)!=-floatMax||force::mixAudioOutput(.25f,doubleInfinity,1.0f,1.0f,0.0f)!=0.0f||force::mixAudioOutput(.25f,doubleNaN,1.0f,1.0f,0.0f)!=0.0f||force::mixAudioOutput(.25f,100.0,1.0f,1.0f,1.0f)!=.25f){std::cerr<<"Safe final dry/wet mix failed\\n";return 23;}
    const auto normalStereo=force::safeGainAndEncode(.25f,-.25f,2.0f,false);
    const auto normalMidSide=force::safeGainAndEncode(.25f,-.25f,2.0f,true);
    const auto extremeMidSide=force::safeGainAndEncode(floatMax,-floatMax,15.85f,true);
    const auto extremeMonoMidSide=force::safeGainAndEncode(floatMax,floatMax,15.85f,true);
    if(normalStereo[0]!=.5f||normalStereo[1]!=-.5f||std::abs(normalMidSide[0])>1.0e-7f||std::abs(normalMidSide[1]-.70710678f)>1.0e-6f||extremeMidSide[0]!=0.0f||extremeMidSide[1]!=floatMax||extremeMonoMidSide[0]!=floatMax||extremeMonoMidSide[1]!=0.0f){std::cerr<<"Safe input gain or Mid/Side encoding failed\\n";return 26;}
    const float notANumber=std::numeric_limits<float>::quiet_NaN(),infinity=std::numeric_limits<float>::infinity();
    if(force::finiteValue(notANumber,-18.0f)!=-18.0f||force::finiteValue(infinity,2.0f)!=2.0f||force::finiteValue(-infinity,20.0f)!=20.0f||force::finiteSample(notANumber)!=0.0f||force::finiteSample(infinity)!=0.0f||force::finiteSample(-infinity)!=0.0f||force::finiteSample(.5f)!=.5f){std::cerr<<"Audio input sanitization failed\\n";return 10;}
    for(int splitCount=2;splitCount<=4;++splitCount){
        const auto sanitized=force::constrainCrossovers({notANumber,infinity,-infinity,notANumber},splitCount);
        for(int i=0;i<splitCount;++i){
            const float frequency=sanitized[static_cast<size_t>(i)];
            if(!std::isfinite(frequency)||frequency<20.0f||frequency>20000.0f){std::cerr<<"Non-finite crossover request escaped the audio range\n";return 7;}
            if(i>0&&frequency<sanitized[static_cast<size_t>(i-1)]+std::max(1.0f,sanitized[static_cast<size_t>(i-1)]*.01f)){std::cerr<<"Non-finite crossover request produced overlapping bands\n";return 7;}
        }
    }
    for(const double invalidRate:{0.0,static_cast<double>(notANumber),static_cast<double>(infinity)}){
        force::ComplementarySplit hostileSplit;
        hostileSplit.set(notANumber,invalidRate,4);
        float low=0.0f,high=0.0f;
        hostileSplit.process(notANumber,low,high);
        if(!std::isfinite(low)||!std::isfinite(high)){std::cerr<<"Invalid crossover input contaminated filter output\\n";return 9;}
        hostileSplit.set(1000.0,48000.0,4);
        hostileSplit.process(.25f,low,high);
        if(!std::isfinite(low)||!std::isfinite(high)||std::abs((low+high)-.25f)>1.0e-6f){std::cerr<<"Crossover filter failed to recover after invalid input\\n";return 9;}
    }
    constexpr double sidechainRates[]={44100.0,48000.0,88200.0,96000.0,192000.0};
    constexpr double sidechainCutoffs[]={40.0,120.0,1000.0};
    for(double rate:sidechainRates){
        for(double cutoff:sidechainCutoffs){
            auto measuredGain=[&](double frequency){
                force::Compressor filter;
                double inputEnergy=0.0,outputEnergy=0.0;
                const int total=static_cast<int>(rate*.2),measureFrom=static_cast<int>(rate*.1);
                for(int n=0;n<total;++n){
                    const float input=std::sin(2.0*3.141592653589793*frequency*n/rate);
                    const float output=filter.filterSidechainWithCoefficient(input,force::sidechainHighPassPole(static_cast<float>(rate),static_cast<float>(cutoff)),1.0f);
                    if(n>=measureFrom){inputEnergy+=input*input;outputEnergy+=output*output;}
                }
                return std::sqrt(outputEnergy/inputEnergy);
            };
            const double belowCutoff=measuredGain(cutoff*.5);
            const double corner=measuredGain(cutoff);
            const double aboveCutoff=measuredGain(cutoff*4.0);
            if(!std::isfinite(belowCutoff)||belowCutoff>.52||std::abs(corner-.7071067811865476)>.01||aboveCutoff<.90){
                std::cerr<<"Sidechain high-pass response failed at "<<rate<<" Hz / "<<cutoff<<" Hz: "<<belowCutoff<<", "<<corner<<", "<<aboveCutoff<<"\\n";return 12;
            }
        }
    }
    force::Compressor sidechainBypass;
    for(int n=0;n<256;++n){const float input=.75f*std::sin(2.0*3.141592653589793*1000.0*n/sr);if(sidechainBypass.filterSidechain(input,sr,0.0f)!=input){std::cerr<<"Disabled sidechain filter changed the detector signal\\n";return 12;}}
    sidechainBypass.filterSidechain(.5f,sr,120.0f);sidechainBypass.reset();if(sidechainBypass.sidechainInputState!=0||sidechainBypass.sidechainOutputState!=0){std::cerr<<"Sidechain filter reset failed\\n";return 12;}
    force::Compressor extremeCompressor;
    const float maxFloat=std::numeric_limits<float>::max();
    const float extremeOutput=extremeCompressor.process(maxFloat,0.0f,48000.0f,-18.0f,1.0f,10.0f,120.0f,0.0f,24.0f,1.0f,force::Circuit::clean);
    if(!std::isfinite(extremeOutput)||extremeOutput!=maxFloat){std::cerr<<"Makeup gain overflow was not safely bounded\\n";return 15;}
    const float negativeExtremeOutput=extremeCompressor.process(-maxFloat,0.0f,48000.0f,-18.0f,1.0f,10.0f,120.0f,0.0f,24.0f,1.0f,force::Circuit::clean);
    if(!std::isfinite(negativeExtremeOutput)||negativeExtremeOutput!=-maxFloat){std::cerr<<"Negative makeup gain overflow was not safely bounded\\n";return 15;}
    for(int algorithm=0;algorithm<=5;++algorithm){
        force::Compressor stress;
        const auto circuit=static_cast<force::Circuit>(algorithm);
        const float hostile=stress.process(.5f,maxFloat,48000.0f,-18.0f,4.0f,10.0f,120.0f,6.0f,0.0f,1.0f,circuit);
        if(!std::isfinite(hostile)||!std::isfinite(stress.envelope)||!std::isfinite(stress.slowEnvelope)||!std::isfinite(stress.rmsEnvelope)||!std::isfinite(stress.activity)||!std::isfinite(stress.gainReductionDb)){std::cerr<<"Extreme detector contaminated compressor algorithm "<<algorithm<<"\\n";return 24;}
        const float recovered=stress.process(.25f,.3f,48000.0f,-18.0f,4.0f,10.0f,120.0f,6.0f,0.0f,1.0f,circuit);
        if(!std::isfinite(recovered)||!std::isfinite(stress.envelope)||!std::isfinite(stress.rmsEnvelope)){std::cerr<<"Compressor algorithm "<<algorithm<<" failed to recover after extreme detector level\\n";return 24;}
    }
    force::Compressor linkedLeft,linkedRight;
    for(int n=0;n<static_cast<int>(sr*.05);++n){
        linkedLeft.process(.8f,.8f,sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::clean);
        linkedRight.process(.2f,.2f,sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::clean);
    }
    const float commonGain=linkedLeft.process(1.0f,.8f,sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::clean);
    linkedRight.copyGainStateFrom(linkedLeft);
    if(std::abs(linkedLeft.envelope-linkedRight.envelope)>1.0e-7f||std::abs(linkedLeft.gainReductionDb-linkedRight.gainReductionDb)>1.0e-7f){std::cerr<<"Fully linked compressor channels did not share gain state\\n";return 17;}
    const float linkedGainLeft=linkedLeft.process(.8f,.8f,sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::clean);
    const float linkedGainRight=linkedRight.process(.2f,.8f,sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::clean);
    if(!std::isfinite(commonGain)||!std::isfinite(linkedGainLeft)||!std::isfinite(linkedGainRight)||std::abs(linkedGainLeft/.8f-linkedGainRight/.2f)>1.0e-5f){std::cerr<<"Stereo-linked channels did not share the same gain\\n";return 17;}
    force::Compressor comp;double before=0,after=0;
    for(int n=0;n<sr/2;++n){float x=.8f*std::sin(2.0*3.141592653589793*100.0*n/sr);float y=comp.process(x,x,sr,-18,4,5,80,6,0,1,force::Circuit::clean);if(n>sr/10){before+=x*x;after+=y*y;}}
    if(!(after<before)){std::cerr<<"Compressor did not reduce a signal above threshold\n";return 2;}
    std::array<std::array<float,3>,6> modelResponse{};
    constexpr force::Circuit circuits[]={force::Circuit::clean,force::Circuit::vca,force::Circuit::fet,force::Circuit::opto,force::Circuit::variMu,force::Circuit::adaptive};
    for(size_t model=0;model<modelResponse.size();++model){force::Compressor instance;for(int n=0;n<sr*.6;++n){const bool burst=n>=sr*.5&&n<sr*.51;const float amplitude=burst?.9f:.08f;const float x=amplitude*std::sin(2.0*3.141592653589793*1000.0*n/sr);instance.process(x,std::abs(x),sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,circuits[model]);if(n==static_cast<int>(sr*.501))modelResponse[model][0]=instance.gainReductionDb;if(n==static_cast<int>(sr*.509))modelResponse[model][1]=instance.gainReductionDb;if(n==static_cast<int>(sr*.54))modelResponse[model][2]=instance.gainReductionDb;}}
    if(modelResponse[2][0]<modelResponse[0][0]+2.0f){std::cerr<<"FET mode is not responding faster than Clean Digital\n";return 3;}
    if(modelResponse[1][2]<modelResponse[0][2]+.5f){std::cerr<<"VCA mode is not showing its RMS release behavior\n";return 3;}
    if(modelResponse[3][1]>modelResponse[0][1]-1.0f){std::cerr<<"Opto mode is not showing its slow optical response\n";return 3;}
    if(modelResponse[4][1]>modelResponse[0][1]-1.0f){std::cerr<<"Vari-Mu mode is not showing its adaptive ratio curve\n";return 3;}
    if(modelResponse[5][0]<modelResponse[0][0]+.2f){std::cerr<<"Adaptive mode is not adapting its transient response\n";return 3;}
    float adaptiveActivityAt44100=0.0f;
    constexpr double adaptiveRates[]={44100.0,48000.0,88200.0,96000.0,192000.0};
    for(double rate:adaptiveRates){
        force::Compressor adaptiveRate;
        const int total=static_cast<int>(rate*.5);
        for(int n=0;n<total;++n){
            const double seconds=static_cast<double>(n)/rate;
            const float detector=seconds<.20?.15f:seconds<.25?.95f:.08f;
            adaptiveRate.process(0.0f,detector,static_cast<float>(rate),-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,force::Circuit::adaptive);
        }
        if(rate==44100.0)adaptiveActivityAt44100=adaptiveRate.activity;
        else if(std::abs(adaptiveRate.activity-adaptiveActivityAt44100)>.015f){std::cerr<<"Adaptive response changed with sample rate: "<<rate<<" Hz\\n";return 16;}
    }
    constexpr double modelRates[]={44100.0,48000.0,88200.0,96000.0,192000.0};
    std::array<std::array<float,3>,6> referenceModelLevels{};
    bool haveModelReference=false;
    for(double rate:modelRates){
        for(size_t model=0;model<std::size(circuits);++model){
            force::Compressor rateModel;
            std::array<float,3> levels{};
            const int sampleTimes[]={static_cast<int>(rate*.24),static_cast<int>(rate*.26),static_cast<int>(rate*.40)};
            const int total=static_cast<int>(rate*.5);
            for(int n=0;n<total;++n){
                const double seconds=static_cast<double>(n)/rate;
                const float detector=seconds<.20?.15f:seconds<.25?.95f:.08f;
                rateModel.process(0.0f,detector,static_cast<float>(rate),-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,circuits[model]);
                for(size_t point=0;point<levels.size();++point)if(n==sampleTimes[point])levels[point]=rateModel.gainReductionDb;
            }
            if(!haveModelReference)referenceModelLevels[model]=levels;
            else for(size_t point=0;point<levels.size();++point)if(std::abs(levels[point]-referenceModelLevels[model][point])>.25f){std::cerr<<"Compression model "<<model<<" changed by more than 0.25 dB at "<<rate<<" Hz / sample "<<point<<"\\n";return 25;}
        }
        haveModelReference=true;
    }
    comp.filterSidechain(.75f,sr,120.0f);comp.reset();if(comp.envelope!=0||comp.slowEnvelope!=0||comp.rmsEnvelope!=0||comp.sidechainInputState!=0||comp.sidechainOutputState!=0||comp.activity!=0||comp.gainReductionDb!=0||comp.adaptiveActivitySampleRate!=0||comp.adaptiveActivityCoefficient!=0||comp.sidechainFilterSampleRate!=0||comp.sidechainFilterFrequency!=0||comp.sidechainFilterCoefficient!=1.0f){std::cerr<<"Compressor reset failed\n";return 4;}
    const float invalid=std::numeric_limits<float>::quiet_NaN(),infinite=std::numeric_limits<float>::infinity();
    for(force::Circuit circuit:circuits){
        force::Compressor hostile;
        const float sanitizedOutput=hostile.process(invalid,infinite,invalid,invalid,infinite,invalid,-infinite,invalid,infinite,invalid,circuit);
        if(!std::isfinite(sanitizedOutput)||!std::isfinite(hostile.envelope)||!std::isfinite(hostile.slowEnvelope)||!std::isfinite(hostile.rmsEnvelope)||!std::isfinite(hostile.sidechainInputState)||!std::isfinite(hostile.activity)||!std::isfinite(hostile.gainReductionDb)){std::cerr<<"Invalid host values contaminated compressor state\n";return 8;}
        const float recoveredOutput=hostile.process(.8f,.8f,48000.0f,-18.0f,4.0f,10.0f,120.0f,6.0f,0.0f,1.0f,circuit);
        if(!std::isfinite(recoveredOutput)||!std::isfinite(hostile.gainReductionDb)){std::cerr<<"Compressor failed to recover after invalid host values\n";return 8;}
    }
    constexpr double sampleRates[]={44100.0,48000.0,88200.0,96000.0,192000.0};
    unsigned int randomState=0xF04CE123u;
    auto randomUnit=[&](){randomState=randomState*1664525u+1013904223u;return static_cast<float>(randomState>>8)*(1.0f/16777215.0f);};
    for(double rate:sampleRates){
        for(force::Circuit circuit:circuits){
            force::Compressor swept;
            float threshold=-18.0f,ratio=4.0f,attack=8.0f,release=120.0f,knee=6.0f,makeup=0.0f,mix=1.0f;
            for(int n=0;n<8192;++n){
                if((n&63)==0){
                    threshold=-60.0f+60.0f*randomUnit();ratio=1.0f+19.0f*randomUnit();attack=.1f+199.9f*randomUnit();release=5.0f+995.0f*randomUnit();knee=24.0f*randomUnit();makeup=-24.0f+48.0f*randomUnit();mix=randomUnit();
                }
                const float phase=2.0f*3.14159265358979323846f*1000.0f*static_cast<float>(n)/static_cast<float>(rate);
                const float noise=-.2f+.4f*randomUnit();
                const float input=.85f*std::sin(phase)+noise;
                const float output=swept.process(input,std::abs(input),static_cast<float>(rate),threshold,ratio,attack,release,knee,makeup,mix,circuit);
                if(!std::isfinite(output)||std::abs(output)>25.0f||!std::isfinite(swept.envelope)||!std::isfinite(swept.slowEnvelope)||!std::isfinite(swept.rmsEnvelope)||!std::isfinite(swept.sidechainInputState)||!std::isfinite(swept.sidechainOutputState)||!std::isfinite(swept.activity)||!std::isfinite(swept.gainReductionDb)||swept.gainReductionDb>120.0f){std::cerr<<"Parameter sweep produced an invalid compressor state or output\n";return 5;}
            }
        }
    }
    for(double rate:sampleRates){
        for(int order=1;order<=4;++order){
            force::ComplementarySplit split;split.set(20000.0,rate,order);
            for(int n=0;n<4096;++n){const float input=(n==0?1.0f:.5f*std::sin(2.0*3.141592653589793*17000.0*n/rate));float low=0,high=0;split.process(input,low,high);if(!std::isfinite(low)||!std::isfinite(high)||std::abs((low+high)-input)>1.0e-6f){std::cerr<<"Crossover stress sweep failed at an extreme frequency\n";return 6;}}
        }
    }
    std::cout<<"Crossovers, six compression models, parameter sweeps and reset passed\n";return 0;
}
