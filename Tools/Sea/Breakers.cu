// Damped linear water waves on the surveyed sea floor. Solve each
// frequency at its own dispersive phase speed. A pair of quadrature
// amplitudes per swell is enough to animate the response indefinitely,
// including refraction over shoals and interference under the arch.
#include <cuda_runtime.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr int Width=2048, Height=4096, Count=Width*Height, Block=256;
constexpr float dx=.5f,gravity=9.81f,tau=6.283185307179586f;

void checked(cudaError_t status,const char *call)
{
    if(status!=cudaSuccess){
        std::fprintf(stderr,"%s: %s\n",call,cudaGetErrorString(status));
        std::exit(2);
    }
}
#define GPU(CALL) checked((CALL),#CALL)
__device__ float sq(float a){return a*a;}
__device__ float saturate(float x){return fminf(1.f,fmaxf(0.f,x));}

__global__ void bathymetry(const float *depth,float2 *courant,float2 *source,float omega,
                            float dt,float oblique)
{
    int i=blockIdx.x*Block+threadIdx.x;
    int x=i%Width,y=i/Width;
    int edge=min(min(x,Width-1-x),min(y,Height-1-y));
    courant[i]={0.f,0.f};
    source[i]={0.f,0.f};
    if(depth[i]<=0.f || !edge)return;
    // omega^2 = g k tanh(k d). Below two feet waves have already
    // broken. Limit the speed there and absorb the lost energy.
    float d=fmaxf(.58f,depth[i]);
    float a=0.f,b=3.5f;
    for(int j=0;j<19;++j){
        float mid=(a+b)*.5f;
        if(gravity*mid*tanhf(mid*d)<omega*omega)a=mid;
        else b=mid;
    }
    float c=omega/b;
    float friction=.00147f+.196f*sq(saturate(1.f-d/5.8f))+.637f*sq(saturate(1.f-d/1.46f));
    float sponge=.237f*sq(saturate(1.f-edge/58.f));
    courant[i]={sq(c*dt/dx),fmaxf(0.f,1.f-dt*friction-sponge)};
    // A full incident front at the offshore edge. The row facing
    // out to sea goes into the damping strip. Drive the simulation
    // coherently across the whole channel, even behind small islands.
    if(x==Width-83) {
        float k=omega*omega/gravity;
        float phase=k*dx*(oblique*(y-Height/2.f)+sqrtf(1.f-oblique*oblique)*x);
        float strength=2.f*omega*dt*c*dt/dx*sqrtf(1.f-oblique*oblique);
        strength*=saturate((edge-10.f)/61.f);
        source[i]={cosf(phase)*strength,-sinf(phase)*strength};
    }
}

// Harmonic mean on a wet face. A dry neighbour contributes zero
// flux, rather than forcing the reflected wave height to vanish.
__forceinline__ __device__ float flux(float a,float b,float delta) {
    return 2.f*a*b/(a+b+1.e-15f)*delta;
}
__global__ void advance(const float2 *__restrict__ c,const float2 *__restrict__ source,
                        const float *__restrict__ level,float *__restrict__ previous,
                        float2 *sum,float cosine,float sine,float drive,float listen)
{
    int i=blockIdx.x*Block+threadIdx.x;
    float2 law=c[i];
    if(law.x==0.f)return;
    float h=level[i];
    float laplace=flux(law.x,c[i+1].x,level[i+1]-h)+flux(law.x,c[i-1].x,level[i-1]-h)
        +flux(law.x,c[i+Width].x,level[i+Width]-h)+flux(law.x,c[i-Width].x,level[i-Width]-h);
    float pump=0.f;
    if(i%Width==Width-83)pump=(source[i].x*cosine+source[i].y*sine)*drive;
    previous[i]=h+law.y*(h-previous[i])+laplace+pump;
    if(listen>0.f) {
        float2 s=sum[i];
        s.x+=h*cosine*listen;
        s.y+=h*sine*listen;
        sum[i]=s;
    }
}
}
int main(int argc,char **argv)
{
    if(argc!=3){std::fprintf(stderr,"Usage: breakers Depth.raw Surf.raw\n");return 1;}
    std::vector<float> host(Count);
    std::vector<float2> channel(Count);
    std::vector<float4> out(Count);
    FILE *input=std::fopen(argv[1],"rb");
    if(!input || std::fread(host.data(),sizeof(float),Count,input)!=Count ||
        std::fgetc(input)!=EOF || std::fclose(input))return 3;
    float *depth,*old,*level;
    float2 *law,*drive,*sum;
    for(float **p:{&depth,&old,&level})GPU(cudaMalloc(p,Count*sizeof(float)));
    for(float2 **p:{&law,&drive,&sum})GPU(cudaMalloc(p,Count*sizeof(float2)));
    GPU(cudaMemcpy(depth,host.data(),Count*sizeof(float),cudaMemcpyHostToDevice));
    for(int n=0;n<2;n++){
        float omega=n?1.532f:2.173f;
        float oblique=n?-.472f:.372f;
        int count=n?96:72,periods=n?48:86,observe=8;
        float dt=tau/(omega*count);
        if(gravity/omega*dt/dx>.69f)return 4;
        std::printf("Field %d, %.3f rad/s, %.3f s/step, %d steps\n",n,omega,dt,periods*count);
        std::fflush(stdout);
        GPU(cudaMemset(old,0,Count*sizeof(float)));
        GPU(cudaMemset(level,0,Count*sizeof(float)));
        GPU(cudaMemset(sum,0,Count*sizeof(float2)));
        bathymetry<<<Count/Block,Block>>>(depth,law,drive,omega,dt,oblique);
        for(int t=0;t<periods*count;t++){
            float phase=tau*(t%count)/count;
            float gain=.5f-.5f*cosf(.5f*tau*std::min(1.f,t/(5.f*count)));
            float listen=t>=(periods-observe)*count?2.f/(observe*count):0.f;
            advance<<<Count/Block,Block>>>(law,drive,level,old,sum,cosf(phase),sinf(phase),gain,listen);
            std::swap(level,old);
        }
        GPU(cudaGetLastError());
        GPU(cudaMemcpy(channel.data(),sum,Count*sizeof(float2),cudaMemcpyDeviceToHost));
        for(int i=0;i<Count;++i){
            if(n){out[i].z=channel[i].x;out[i].w=channel[i].y;}
            else{out[i].x=channel[i].x;out[i].y=channel[i].y;}
        }
    }
    FILE *file=std::fopen(argv[2],"wb");
    if(!file||std::fwrite(out.data(),sizeof(float4),Count,file)!=Count||std::fclose(file))return 5;
    for(float *p:{depth,old,level})GPU(cudaFree(p));
    for(float2 *p:{law,drive,sum})GPU(cudaFree(p));
    return 0;
}
