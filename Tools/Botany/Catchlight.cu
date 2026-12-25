// Monthly exposure above the valley. Sweep the local horizon for every
// slope on the two-metre plate. Use the same cell definition and analysis
// on CUDA or the CPU. Only the baked light field is needed by thaw.py.
// nvcc -O3 -std=c++17 -arch=native Catchlight.cu -o catchlight
// c++ -O3 -std=c++17 -pthread -x c++ Catchlight.cu -o catchlight
// ./catchlight Spring.pwv light.raw [sample stride]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#ifdef __CUDACC__
#include <cuda_runtime.h>
#define SURVEY __device__ __forceinline__
#else
#define SURVEY inline
#endif

struct Cell
{
    uint16_t bed,water;
    uint8_t stone,forest,grass,road;
};
struct Exposure
{
    float warmth,daylight,sky,lee;
};
static_assert(sizeof(Cell)==8 && sizeof(Exposure)==16);
constexpr float Pi=3.141592653589793f;
constexpr int N=2561;
SURVEY float unit(float a){return fminf(1.f,fmaxf(0.f,a));}

SURVEY float sample(const Cell *atlas,int i,int j)
{
    i=i<0?0:i>=N?N-1:i;
    j=j<0?0:j>=N?N-1:j;
    const Cell &p=atlas[j*N+i];
    return .025f*fmaxf(float(p.bed)-3840.f,float(p.water));
}

// The source has x east and y south. Interpolate the same two-metre
// columns in each ray. Gradually lengthen steps beyond the closest ribs.
SURVEY float horizon(const Cell *atlas,int i,int j,float z,float east,float south)
{
    float slope=0.f;
    for(float d=1.f;d<914.f;d=d*1.091f+.677f)
    {
        float u=i+d*east,v=j+d*south;
        if(u<0.f || u>=N-1 || v<0.f || v>=N-1)break;
        int x=int(u),y=int(v);
        float a=u-x,b=v-y;
        float row=sample(atlas,x,y)*(1.f-a)+a*sample(atlas,x+1,y);
        float next=sample(atlas,x,y+1)*(1.f-a)+a*sample(atlas,x+1,y+1);
        float h=row+b*(next-row);
        slope=fmaxf(slope,(h-z)/(.047f+2.f*d));
    }
    return slope;
}

SURVEY Exposure solar(const Cell *atlas,int i,int j)
{
    float z=sample(atlas,i,j);
    if(z<292.f)return {0,0,0,0};
    // A spring arc above the southern sky, from the north-east in the
    // morning to the north-west in the evening. This is a light budget
    // for plants, independent of the time of day used to light the game.
    float nx=(sample(atlas,i-2,j)-sample(atlas,i+2,j))*.125f;
    float ny=(sample(atlas,i,j-2)-sample(atlas,i,j+2))*.125f;
    float inv=1.f/sqrtf(1.f+nx*nx+ny*ny);
    float energy=0.f,sun=0.f,flat=0.f;
    constexpr int Steps=68;
    constexpr float sinLat=.723f,cosLat=.69085f,sinDec=.328f,cosDec=.9446777f;
    for(int n=0;n<Steps;n++)
    {
        float t=3.94f*((n+.5f)/Steps-.5f);
        float east=-cosDec*sinf(t);
        float south=cosDec*cosf(t)*sinLat-sinDec*cosLat;
        float up=sinDec*sinLat+cosDec*cosLat*cosf(t);
        if(up<=0.f)continue;
        flat+=up;
        float h=1.f/sqrtf(east*east+south*south);
        float pitch=horizon(atlas,i,j,z+.258f,h*east,h*south);
        float clear=unit(.5f+(up-pitch/h)*37.2f);
        energy+=fmaxf(0.f,(up+east*nx+south*ny)*inv)*clear;
        sun+=clear;
    }
    // Integrate the visible projected dome and the shelter from the
    // same general direction as the prevailing breeze in the game.
    float sky=0.f,lee=0.f,weights=0.f;
    constexpr int Arc=48;
    for(int n=0;n<Arc;++n)
    {
        float t=Pi*2.f*n/Arc;
        float x=cosf(t),y=sinf(t);
        float u=horizon(atlas,i,j,z+.548f,x,y);
        float weight=unit(-.84f*x-.5426f*y);
        weight*=weight;
        weight*=weight*weight;
        lee+=weight*unit(.97f*u);
        weights+=weight;
        sky+=1.f/(1.f+u*u);
    }
    return {energy/flat,sun/Steps,sky/Arc,lee/weights};
}

#ifdef __CUDACC__
__global__ void cast(const Cell *atlas,Exposure *output,int width,int stride)
{
    int u=blockIdx.x*blockDim.x+threadIdx.x;
    int v=blockIdx.y*blockDim.y+threadIdx.y;
    if(u<width && v<width)output[u+width*v]=solar(atlas,u*stride,v*stride);
}
void check(cudaError_t ok)
{
    if(ok!=cudaSuccess){std::fprintf(stderr,"%s\n",cudaGetErrorString(ok));std::exit(2);}
}
#endif

int main(int argc,char **argv)
{
    if(argc<3 || argc>4)return 1;
    int stride=argc==4?std::atoi(argv[3]):1;
    if(stride<1 || stride>N)return 1;
    int width=(N-1)/stride+1;
    std::vector<Cell> map(N*N);
    std::vector<Exposure> output(width*width);
    FILE *file=std::fopen(argv[1],"rb");
    if(!file || std::fread(map.data(),sizeof(Cell),map.size(),file)!=map.size() || std::fgetc(file)!=EOF)return 2;
    std::fclose(file);
#ifdef __CUDACC__
    Cell *source;
    Exposure *dest;
    check(cudaMalloc(&source,sizeof(Cell)*map.size()));
    check(cudaMalloc(&dest,sizeof(Exposure)*output.size()));
    check(cudaMemcpy(source,map.data(),map.size()*sizeof(Cell),cudaMemcpyHostToDevice));
    cast<<<dim3((width+15)/16,(width+7)/8),dim3(16,8)>>>(source,dest,width,stride);
    check(cudaGetLastError());
    check(cudaMemcpy(output.data(),dest,output.size()*sizeof(Exposure),cudaMemcpyDeviceToHost));
    check(cudaFree(source));check(cudaFree(dest));
#else
    int count=std::max(1,std::min(18,int(std::thread::hardware_concurrency())));
    std::vector<std::thread> team;
    for(int k=0;k<count;++k)
        team.emplace_back([&,k](){
            for(int y=k;y<width;y+=count)for(int x=0;x<width;++x)
                output[x+width*y]=solar(map.data(),x*stride,y*stride);
        });
    for(auto &worker:team)worker.join();
#endif
    file=std::fopen(argv[2],"wb");
    if(!file || std::fwrite(output.data(),sizeof(Exposure),output.size(),file)!=output.size())return 3;
    std::printf("Sunrise to sunset, %d x %d daylight, sky and lee samples\n",width,width);
    return std::fclose(file)!=0;
}
