#include "rysound/engine.h"
#include <cassert>
#include <cmath>
int main(){ assert(rysound_abi_version()==0x00010000u); float x[]={0.5f,-0.5f,2.0f,-2.0f}; assert(rysound_set_gain(0)==0); assert(rysound_set_limiter(0.8f)==0); assert(rysound_process(x,2,2)==0); assert(std::fabs(x[0]-0.5f)<0.0001f); assert(std::fabs(x[2]-0.8f)<0.0001f); assert(std::fabs(x[3]+0.8f)<0.0001f); assert(rysound_set_gain(99)==-1); assert(rysound_process(nullptr,1,2)==-1); }
