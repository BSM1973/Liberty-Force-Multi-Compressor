#include "Dynamics.h"
#include <cmath>
#include <iostream>

int main(){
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
    unsigned int randomState=0x51A7C0DEu;
    for(int test=0;test<20000;++test){
        std::array<float,4> requested{};
        for(auto& frequency:requested){randomState=randomState*1664525u+1013904223u;frequency=static_cast<float>(randomState%4000001u)*.01f-5000.0f;}
        for(int splitCount=2;splitCount<=4;++splitCount){
            const auto constrained=force::constrainCrossovers(requested,splitCount);
            for(int i=0;i<splitCount;++i){
                const float frequency=constrained[static_cast<size_t>(i)];
                if(!std::isfinite(frequency)||frequency<20.0f||frequency>20000.0f){std::cerr<<"Random crossover request escaped the finite audio range\\n";return 6;}
                if(i>0){const float minimumGap=std::max(1.0f,constrained[static_cast<size_t>(i-1)]*.01f);if(frequency+0.001f<constrained[static_cast<size_t>(i-1)]+minimumGap){std::cerr<<"Random crossover request produced overlapping bands\\n";return 6;}}
            }
        }
    }
    force::Compressor comp;double before=0,after=0;
    for(int n=0;n<sr/2;++n){float x=.8f*std::sin(2.0*3.141592653589793*100.0*n/sr);float y=comp.process(x,x,sr,-18,4,5,80,6,0,1,20,force::Circuit::clean);if(n>sr/10){before+=x*x;after+=y*y;}}
    if(!(after<before)){std::cerr<<"Compressor did not reduce a signal above threshold\n";return 2;}
    std::array<std::array<float,3>,6> modelResponse{};
    constexpr force::Circuit circuits[]={force::Circuit::clean,force::Circuit::vca,force::Circuit::fet,force::Circuit::opto,force::Circuit::variMu,force::Circuit::adaptive};
    for(size_t model=0;model<modelResponse.size();++model){force::Compressor instance;for(int n=0;n<sr*.6;++n){const bool burst=n>=sr*.5&&n<sr*.51;const float amplitude=burst?.9f:.08f;const float x=amplitude*std::sin(2.0*3.141592653589793*1000.0*n/sr);instance.process(x,std::abs(x),sr,-18.0f,4.0f,8.0f,120.0f,6.0f,0.0f,1.0f,0.0f,circuits[model]);if(n==static_cast<int>(sr*.501))modelResponse[model][0]=instance.gainReductionDb;if(n==static_cast<int>(sr*.509))modelResponse[model][1]=instance.gainReductionDb;if(n==static_cast<int>(sr*.54))modelResponse[model][2]=instance.gainReductionDb;}}
    if(modelResponse[2][0]<modelResponse[0][0]+2.0f){std::cerr<<"FET mode is not responding faster than Clean Digital\n";return 3;}
    if(modelResponse[1][2]<modelResponse[0][2]+.5f){std::cerr<<"VCA mode is not showing its RMS release behavior\n";return 3;}
    if(modelResponse[3][1]>modelResponse[0][1]-1.0f){std::cerr<<"Opto mode is not showing its slow optical response\n";return 3;}
    if(modelResponse[4][1]>modelResponse[0][1]-1.0f){std::cerr<<"Vari-Mu mode is not showing its adaptive ratio curve\n";return 3;}
    if(modelResponse[5][0]<modelResponse[0][0]+.2f){std::cerr<<"Adaptive mode is not adapting its transient response\n";return 3;}
    comp.reset();if(comp.envelope!=0||comp.slowEnvelope!=0||comp.rmsEnvelope!=0||comp.hpState!=0||comp.activity!=0){std::cerr<<"Compressor reset failed\n";return 4;}
    std::cout<<"Crossovers, six distinct compression models and reset passed\n";return 0;
}
