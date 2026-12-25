// Surface foam in a periodic patch. Massless bubbles follow a horizontal,
// weakly compressible surface current. Convergence squeezes them together.
// Lifetimes are finite, and the driving velocity and birth sites repeat
// after 128 time steps. Capture only after the last initial bubbles die.
#include <cuda_runtime.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int Side=960,Cells=Side*Side,Scale=4,Sheet=Side/Scale;
constexpr int Grains=Cells*12,Block=256,Period=128;
constexpr float Tau=6.283185307179586f,Span=8.f,Step=4.f/Period;
struct Cell { float x,y,shear,seed; };
struct Dye { unsigned int full,fresh; };

void checked(cudaError_t status,const char *call)
{
    if(status!=cudaSuccess){
        std::fprintf(stderr,"%s: %s\n",call,cudaGetErrorString(status));
        std::exit(2);
    }
}
#define GPU(CALL) checked((CALL),#CALL)
__device__ unsigned hash32(unsigned a)
{
    a=(a^(a>>16))*0x7feb352dU;
    a=(a^(a>>15))*0x846ca68bU;
    return a^(a>>16);
}
__device__ float unit(unsigned a){return (hash32(a)>>8)*(1.f/16777216.f);}
__device__ float wrap(float a){return a-floorf(a/Side)*Side;}
__device__ int address(int x,int y){return (y+Side)%Side*Side+(x+Side)%Side;}
__device__ float sat(float a){return fminf(1.f,fmaxf(0.f,a));}
__device__ float blend(float a,float b,float k){return a+(b-a)*k;}
__device__ float2 vel(const Cell *velocity,float x,float y)
{
    x=wrap(x);y=wrap(y);
    int i=(int)x,j=(int)y;
    Cell a=velocity[address(i,j)],b=velocity[address(i+1,j)];
    Cell c=velocity[address(i,j+1)],d=velocity[address(i+1,j+1)];
    float u=x-i,v=y-j;
    return {blend(blend(a.x,b.x,u),blend(c.x,d.x,u),v),blend(blend(a.y,b.y,u),blend(c.y,d.y,u),v)};
}

__global__ void current(Cell *target,float t)
{
    int index=blockIdx.x*Block+threadIdx.x;
    float x=Tau*(index%Side)/Side,y=Tau*(index/Side)/Side;
    float du=0,dv=0,compress=0,seed=0;
    // Seven bands with integral wave vectors and temporal frequencies
    // make a continuous spatial and temporal seam. Transverse modes
    // rotate a packet. Longitudinal modes form the bright filaments.
    for(int j=0;j<49;++j)
    {
        int octave=j/7;
        float angle=j*2.39996f+.8f*unit(j+138);
        float k=1.37f*exp2f(.84f*octave)*(.87f+.39f*unit(j+71));
        float a=roundf(k*cosf(angle)),b=roundf(k*sinf(angle));
        float w=1+int(unit(j+244)*(.8f+octave*1.12f));
        float theta=a*x+b*y+w*t*(j&1?1.f:-1.f)+Tau*unit(j+21712);
        float s=__sinf(theta),c=__cosf(theta);
        float amp=.267f*exp2f(-.64f*octave);
        float twist=(j%3==0?.57f:.184f)*(j%2?1.f:-1.f);
        float inv=rsqrtf(a*a+b*b);
        du+=amp*(b*s+a*c*twist)*inv;
        dv+=amp*(-a*s+b*c*twist)*inv;
        compress+=amp*twist*s*Tau/(Span*inv);
        if(octave<3)seed+=s*(.149f-.034f*octave);
    }
    target[index]={du*Step*Side/Span,dv*Step*Side/Span,compress,seed};
}
__global__ void drift(const Cell *field,float2 *bubble,int step,Dye *accum,bool write)
{
    unsigned id=blockIdx.x*Block+threadIdx.x;
    int life=64;
    int age=(id+step)%life;
    float2 a=bubble[id];
    if(age==0)
    {
        unsigned generation=(step/64)&1;
        a={unit(id+generation*Grains)*Side,unit(id+2*Grains+generation*Grains)*Side};
    }
    float2 u=vel(field,a.x,a.y);
    float2 v=vel(field,a.x+u.x*.5f,a.y+u.y*.5f);
    a.x=wrap(a.x+v.x);
    a.y=wrap(a.y+v.y);
    bubble[id]=a;
    if(!write)return;
    float t=(age+.5f)/life;
    float weight=256.f*sat((1.f-t)*5.f)*sat(t*7.f);
    int i=(int)a.x,j=(int)a.y;
    int at=address(i,j);
    atomicAdd(&accum[at].full,__float2uint_rn(weight));
    atomicAdd(&accum[at].fresh,__float2uint_rn(weight*sat(1.5f-3.7f*t)));
}
__global__ void observe(const Cell *field,const Dye *accum,float4 *image)
{
    int index=blockIdx.x*Block+threadIdx.x;
    if(index>=Sheet*Sheet)return;
    int x=index%Sheet*Scale,y=index/Sheet*Scale;
    float foam=0,young=0,curl=0,source=0;
    // A short separable reconstruction kernel preserves foam filaments.
    for(int i=-1;i<=4;i++)for(int j=-1;j<=4;j++)
    {
        int k=address(x+i,y+j);
        float w=(3.5f-fabsf(i-1.5f))*(3.5f-fabsf(j-1.5f))/144.f;
        foam+=accum[k].full*w/(256.f*12.f);
        young+=accum[k].fresh*w/(256.f*12.f);
        curl+=field[k].shear*w;
        source+=field[k].seed*w;
    }
    image[index]={foam,young,curl,source};
}
}

int main(int argc,char **argv)
{
    if(argc!=2){std::fprintf(stderr,"Usage: whitewater Bubbles.raw\n");return 1;}
    Cell *field;
    float2 *bubble;
    Dye *accum;
    float4 *image;
    const int texels=Sheet*Sheet*(Period/2+1);
    GPU(cudaMalloc(&field,Cells*sizeof(Cell)));
    GPU(cudaMalloc(&bubble,Grains*sizeof(float2)));
    GPU(cudaMalloc(&accum,Cells*sizeof(Dye)));
    GPU(cudaMalloc(&image,texels*sizeof(float4)));
    GPU(cudaMemset(bubble,0,Grains*sizeof(float2)));
    for(int i=-64;i<=Period;i++)
    {
        bool write=i>=0 && i%2==0;
        if(write)GPU(cudaMemset(accum,0,Cells*sizeof(Dye)));
        int tick=(i+Period)%Period;
        current<<<Cells/Block,Block>>>(field,Tau*tick/Period);
        drift<<<Grains/Block,Block>>>(field,bubble,tick,accum,write);
        if(write)observe<<<(Sheet*Sheet+Block-1)/Block,Block>>>(field,accum,image+Sheet*Sheet*(i/2));
    }
    GPU(cudaGetLastError());
    std::vector<float4> out(texels);
    GPU(cudaMemcpy(out.data(),image,texels*sizeof(float4),cudaMemcpyDeviceToHost));
    float error=0.f;
    for(int i=0;i<Sheet*Sheet;i++)
    {
        float a=out[i].x,b=out[i+texels-Sheet*Sheet].x;
        error=std::max(error,std::abs(a-b));
    }
    std::printf("%d tracked foam grains in %.1f m patch, loop closure %.8f\n",Grains,Span,error);
    if(error>0.f)return 3;
    FILE *dest=std::fopen(argv[1],"wb");
    if(!dest || std::fwrite(out.data(),sizeof(float4),texels,dest)!=texels || std::fclose(dest))return 4;
    GPU(cudaFree(field));GPU(cudaFree(bubble));GPU(cudaFree(accum));GPU(cudaFree(image));
    return 0;
}
