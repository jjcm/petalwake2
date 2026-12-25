// Compile against the exact same source as Unreal. See check.sh.
#include "NeDO/LearnedStep.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <fstream>
#include <vector>

using namespace NeDO;
using namespace std;
static Inference solver;
static Mesh panel;
static float parameters[Parameters], gradient[Capacity*3], reference[Capacity*3], target[3];

template<class T> void read(std::ifstream &file, T *dest, int count=1)
{
    file.read((char*)dest,sizeof(T)*count);
    assert(file);
}

int main(int argc, const char **argv)
{
    ifstream data("Content/Valley/Thread.pwv", ios::binary);
    unsigned header[4];
    read(data,header,4);
    assert(header[1]==Width && header[2]==sizeof(parameters) && header[3]==Checksum);
    read(data,parameters,Parameters);
    assert(argc == 2);
    ifstream f(argv[1], ios::binary);
    int n, e, frames;
    read(f,&n); read(f,&e); read(f,&frames);
    assert(n>0 && n<=Capacity && frames>=20);
    panel.init(n);
    for(int i=0;i<e;++i)
    {
        int pair[2];
        read(f,pair,2);
        assert(panel.connect(pair[0],pair[1]));
    }
    read(f,panel.pinned,n);
    double worst=0, norm=0, scale=0, relative=0;
    Memory base;
    for(int i=0;i<frames;++i)
    {
        Memory history;
        read(f,gradient,n*3);read(f,history.gradient,n*3);read(f,history.delta,n*3);
        read(f,history.logScale,3);
        read(f,reference,n*3); read(f,target,3);
        if(i==frames-2)base=history;
        solver.step(parameters,panel,gradient,history);
        for(int k=0;k<n*3;++k)
        {
            double error=abs(history.delta[k]-reference[k]);
            assert(isfinite(error));
            worst=max(worst,error);
            norm+=error*error;
            relative=max(relative,error/exp(double(target[k%3])));
            if(k<3)scale=max(scale,double(abs(history.logScale[k]-target[k])));
        }
    }
    printf("%d updates x %d vertices. Worst absolute %.9g m, RMS %.9g m, worst per-axis normalized %.9g, log(step) %.9g\n",
           frames,n,worst,sqrt(norm/(3*n*frames)),relative,scale);
    vector<double> times;
    for(int i=0;i<300;++i)
    {
        Memory history=base;
        auto start=chrono::steady_clock::now();
        for(int j=0;j<5;++j)
        {
            gradient[(i+j)%n]=sin(i*.4+j)*.01;
            solver.step(parameters,panel,gradient,history);
        }
        auto end=chrono::steady_clock::now();
        if(i>=20)times.push_back(chrono::duration<double,milli>(end-start).count());
    }
    sort(times.begin(),times.end());
    printf("5 iterations CPU at N=%d, median %.3f ms, p95 %.3f ms\n",n,
           times[times.size()/2],times[(times.size()*95)/100]);
    return worst < 1.e-7 && scale < .00005 && relative < .00005 ? 0 : 1;
}
