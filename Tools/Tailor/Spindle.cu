// Surface profiles for woven twill, brushed felt, calfskin and combed
// strands. Dimensions within each patch are periodic. Each evaluation
// returns millimetres of relief, relative dye concentration and roughness.
// nvcc -O3 -std=c++17 -arch=native Spindle.cu -o spindle
// c++ -O3 -std=c++17 -pthread -x c++ Spindle.cu -o spindle
// ./spindle <raw path> [side=960] [samples per axis=4]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#ifdef __CUDACC__
#include <cuda_runtime.h>
#define THREAD __device__ __forceinline__
#else
#define THREAD inline
#endif

struct Sample
{
    float relief,dye,sheen;
};
constexpr float Tau=6.28318530718f;
THREAD float sq(float a){return a*a;}
THREAD float mix(float a,float b,float t){return a+(b-a)*t;}
THREAD float sat(float a){return fminf(1.f,fmaxf(0.f,a));}
THREAD float blend(float t){return t*t*(3.f-2.f*t);}
THREAD int wrap(int v,int n){return v-(v<0?(v-n+1)/n:v/n)*n;}
THREAD float unit(float v){return v-floorf(v);}
THREAD float hash(int i,int j,uint32_t seed=3581)
{
    uint32_t u=uint32_t(i)*0xfad3726bu+uint32_t(j)*0x6b023279u+seed;
    u^=u>>15;u*=0x2c1b3c6du;u^=u>>12;u*=0x297a2d39u;u^=u>>15;
    return (u>>8)*(1.f/16777216.f);
}
THREAD float field(float u,float v,int a,int b,uint32_t seed=614)
{
    float x=a*u,y=b*v;
    float t=blend(unit(x)),r=blend(unit(y));
    int i=wrap(int(floorf(x)),a),j=wrap(int(floorf(y)),b);
    int ni=wrap(i+1,a),nj=wrap(j+1,b);
    return mix(mix(hash(i,j,seed),hash(ni,j,seed),t),mix(hash(i,nj,seed),hash(ni,nj,seed),t),r)-.5f;
}

// Two over, two under. The diagonal advances by one yarn at each
// crossing. A twisted core peeks through the outer fibres at the ridges.
THREAD Sample twill(float u,float v)
{
    float x=96.f*u+.48f*field(u,v,12,14)+.125f*field(u,v,39,31);
    float y=96.f*v+.38f*field(u,v,16,13,59)+.137f*field(u,v,41,36,85);
    int i=wrap(int(floorf(x)),96),j=wrap(int(floorf(y)),96);
    float p=unit(x)-.5f,q=unit(y)-.5f;
    float a=.331f*(1.f-sq(2.f*p))+.224f*sinf(.25f*Tau*(float(i)+1.14f-y));
    float b=.316f*(1.f-sq(2.f*q))-.224f*sinf(.25f*Tau*(x+.13f-float(j)));
    float t=blend(sat(.5f+7.5f*(a-b)));
    float twist=mix(sinf(Tau*(x*2.f-q*1.92f)),cosf(Tau*(y*2.f+p*1.64f)),t);
    float yarn=mix(hash(73,j),hash(i,104),t)-.5f;
    float rough=field(u,v,376,358);
    float nap=field(u,v,21,15,81);
    float h=fmaxf(a,b)+.043f*twist+.073f*rough+.172f*nap;
    return {h,.85f+.451f*h+.19f*yarn+.061f*twist+.185f*rough, .803f-.041f*twist+.082f*nap};
}

// Each fibre follows a short, curved path through an independently
// varying nap. Look up crossed fibres outside the cell as well as within.
THREAD Sample felt(float u,float v)
{
    float x=u*92.f,y=v*92.f;
    int a=int(floorf(x)),b=int(floorf(y));
    float bulk=field(u,v,7,9)+.61f*field(u,v,18,17)+.45f*field(u,v,43,51);
    float tuft=field(u,v,127,116)+.81f*field(u,v,227,249);
    float fuzz=field(u,v,533,581);
    float height=.16f*bulk+.089f*tuft+.047f*fuzz;
    float tone=1.f+.26f*bulk+.248f*tuft+.213f*fuzz;
    float pelt=0.f;
    for(int j=b-1;j<=b+1;j++)for(int i=a-1;i<=a+1;i++)for(int k=0;k<5;k++)
    {
        int w=wrap(i,92)*5+k,h=wrap(j,92);
        float angle=hash(w,h,91)*Tau;
        float dx=x-i-hash(w,h,38),dy=y-j-hash(w,h,83);
        float t=cosf(angle)*dx+sinf(angle)*dy;
        float r=cosf(angle)*dy-sinf(angle)*dx+.26f*sq(t);
        float cover=sat(1.f-sq(t*1.19f)-sq(r*16.2f));
        pelt=fmaxf(pelt,cover);
        tone+=cover*(.38f*hash(w,h,57)-.133f);
    }
    return {height+.076f*pelt,tone,.899f-.115f*pelt+.062f*bulk};
}

// The two nearest stretched grain cells form a shallow crevice. Denser
// pores are recessed into the raised islands. Oil collects in the valleys.
THREAD float crevice(float u,float v,int a,int b,float sharp)
{
    float x=u*a,y=v*b,r1=8.f,r2=8.f;
    int i=int(floorf(x)),j=int(floorf(y));
    for(int l=j-1;l<=j+1;l++)for(int k=i-1;k<=i+1;k++)
    {
        int s=wrap(k,a),t=wrap(l,b);
        float d=sq(x-k-.064f-.872f*hash(s,t,701))+sq(y-l-.064f-.872f*hash(s,t,989));
        r2=fminf(r2,fmaxf(d,r1));
        r1=fminf(r1,d);
    }
    return sq(sat(1.f-sharp*(sqrtf(r2)-sqrtf(r1))));
}
THREAD Sample calfskin(float u,float v)
{
    float macro=field(u,v,8,6,51)+.6f*field(u,v,18,21);
    float x=u+.028f*field(u,v,7,8)+.005f*field(u,v,28,36)+.004f*field(u,v,107,84);
    float y=v+.037f*field(u,v,7,6,627)+.009f*field(u,v,34,26,13)+.0027f*field(u,v,117,109,18);
    float scar=crevice(x,y,34,51,6.9f);
    float tiny=crevice(y,x,117,89,4.7f);
    float pores=field(u,v,338,311)+.39f*field(u,v,612,554);
    float pit=sq(sat((pores-.255f)*3.66f));
    float fold=field(x,y,29,55)+.43f*field(x,y,66,122);
    float h=.18f*fold-.117f*scar-.046f*tiny-.101f*pit+.06f*macro+.032f*pores;
    return {h,1.02f+.94f*h+.226f*macro-.193f*pit-.082f*scar,.48f-.089f*fold+.138f*scar+.19f*pit+.046f*macro};
}
THREAD Sample strands(float u,float v)
{
    float bending=field(u,v,16,5)+.279f*field(u,v,28,12)+.082f*field(u,v,48,19);
    float x=116.f*u+2.67f*bending;
    float t=unit(x)-.5f;
    float highlight=sqrtf(sat(1.f-4.f*t*t));
    float seed=hash(wrap(int(floorf(x)),116),23,127);
    float bundle=field(u,v,21,4,621);
    float fine=field(x/116.f,v,316,27);
    float h=.126f*highlight+.09f*(seed-.5f)+.257f*bundle+.057f*fine;
    return {h,.716f+.46f*highlight+.277f*fine+.51f*(seed-.5f)+.532f*bundle,.514f-.087f*highlight+.139f*fine+.08f*seed};
}
THREAD Sample bake(int id,int side,int samples)
{
    int patch=id/(side*side),i=id%side,j=(id/side)%side;
    Sample avg={0,0,0};
    for(int b=0;b<samples;b++)for(int a=0;a<samples;a++)
    {
        float x=(i+(a+.5f)/samples)/side,y=(j+(b+.5f)/samples)/side;
        Sample p=patch==0?twill(x,y):patch==1?felt(x,y):patch==2?calfskin(x,y):strands(x,y);
        avg.relief+=p.relief;avg.dye+=p.dye;avg.sheen+=p.sheen;
    }
    float scale=1.f/(samples*samples);
    return {avg.relief*scale,avg.dye*scale,avg.sheen*scale};
}

#ifdef __CUDACC__
static void check(cudaError_t status)
{
    if(status==cudaSuccess)return;
    fprintf(stderr,"%s\n",cudaGetErrorString(status));std::exit(2);
}
__global__ void pattern(Sample *data,int side,int samples)
{
    int id=blockIdx.x*blockDim.x+threadIdx.x;
    if(id<4*side*side)data[id]=bake(id,side,samples);
}
#endif

int main(int argc,char **argv)
{
    if(argc<2 || argc>4)return 1;
    int side=argc>2?atoi(argv[2]):960;
    int samples=argc>3?atoi(argv[3]):4;
    if(side<2 || side>4096 || samples<1 || samples>16)return 1;
    int count=side*side*4;
    std::vector<Sample> data(count);
#ifdef __CUDACC__
    Sample *gpu=nullptr;
    check(cudaMalloc(&gpu,count*sizeof(Sample)));
    pattern<<<(count+255)/256,256>>>(gpu,side,samples);
    check(cudaGetLastError());
    check(cudaMemcpy(data.data(),gpu,count*sizeof(Sample),cudaMemcpyDeviceToHost));
    check(cudaFree(gpu));
#else
    int jobs=std::max(1u,std::min(10u,std::thread::hardware_concurrency()));
    std::vector<std::thread> threads;
    for(int k=0;k<jobs;k++)threads.emplace_back([&,k]{
        for(int row=k;row<4*side;row+=jobs)
            for(int j=row*side;j<(row+1)*side;j++)data[j]=bake(j,side,samples);
    });
    for(auto &job:threads)job.join();
#endif
    FILE *out=fopen(argv[1],"wb");
    if(!out)return 3;
    bool ok=int(fwrite(data.data(),sizeof(Sample),count,out))==count;
    return (fclose(out)==0 && ok)?0:4;
}
