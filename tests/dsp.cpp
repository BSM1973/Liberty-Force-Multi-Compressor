#include "Dynamics.h"
#include <cmath>
#include <iostream>

int main(){
    constexpr double sr=48000.0;
    force::LR4Split split;split.set(1000.0,sr);
    double in=0,out=0;
    for(int n=0;n<sr*2;++n){const float x=0.5f*std::sin(2.0*3.141592653589793*440.0*n/sr);float l=0,h=0;split.process(x,l,h);if(n>sr){in+=x*x;out+=static_cast<double>(l+h)*(l+h);}}
    if(std::abs(10.0*std::log10(out/in))>0.15){std::cerr<<"LR4 crossover is not complementary\n";return 1;}
    force::Compressor comp;double before=0,after=0;
    for(int n=0;n<sr/2;++n){float x=.8f*std::sin(2.0*3.141592653589793*100.0*n/sr);float y=comp.process(x,x,sr,-18,4,5,80,6,0,1,20,force::Circuit::clean);if(n>sr/10){before+=x*x;after+=y*y;}}
    if(!(after<before)){std::cerr<<"Compressor did not reduce a signal above threshold\n";return 2;}
    comp.reset();if(comp.envelope!=0||comp.hpState!=0){std::cerr<<"Compressor reset failed\n";return 3;}
    std::cout<<"Complementary crossover, compression and reset passed\n";return 0;
}
