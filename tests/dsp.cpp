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
    force::Compressor comp;double before=0,after=0;
    for(int n=0;n<sr/2;++n){float x=.8f*std::sin(2.0*3.141592653589793*100.0*n/sr);float y=comp.process(x,x,sr,-18,4,5,80,6,0,1,20,force::Circuit::clean);if(n>sr/10){before+=x*x;after+=y*y;}}
    if(!(after<before)){std::cerr<<"Compressor did not reduce a signal above threshold\n";return 2;}
    comp.reset();if(comp.envelope!=0||comp.hpState!=0){std::cerr<<"Compressor reset failed\n";return 3;}
    std::cout<<"All four complementary crossover slopes, compression and reset passed\n";return 0;
}
