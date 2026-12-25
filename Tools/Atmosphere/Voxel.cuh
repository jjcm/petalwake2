#pragma once

// Small 3D fields used only by the offline lighting solver.
#include <cuda_runtime.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <random>
#include <vector>

inline void checkCuda(cudaError_t status, const char *source, int line)
{
    if(status!=cudaSuccess)
    {
        std::fprintf(stderr,"%s line %d. %s\n",source,line,cudaGetErrorString(status));
        std::exit(2);
    }
}
#define CUDA(x) checkCuda(x,__FILE__,__LINE__)
#define DEVICE __device__ __forceinline__
#define BOTH __host__ __device__ inline

namespace Cloud
{
constexpr float pi=3.14159265358979323846f;
using V=float3;
BOTH V vec(float x,float y,float z){return {x,y,z};}
BOTH V vec(float x){return {x,x,x};}
BOTH V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
BOTH V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
BOTH V operator*(V a,V b){return {a.x*b.x,a.y*b.y,a.z*b.z};}
BOTH V operator*(V a,float w){return {a.x*w,a.y*w,a.z*w};}
BOTH float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
BOTH float length(V a){return sqrtf(dot(a,a));}
BOTH V axis(float azimuth){return {cosf(azimuth),sinf(azimuth),0};}
BOTH V rgb(float4 t){return {t.x,t.y,t.z};}
BOTH float mix(float a,float b,float t){return a+(b-a)*t;}
BOTH float sat(float a){return fminf(1.f,fmaxf(0.f,a));}
BOTH float smooth(float x){x=sat(x);return x*x*(3.f-2.f*x);}
BOTH float ramp(float a,float b,float x){return smooth((x-a)/(b-a));}
DEVICE unsigned char byte(float a){return __float2uint_rn(__saturatef(a)*255.f);}
DEVICE uchar4 pack(float a,float b,float c,float d){return make_uchar4(byte(a),byte(b),byte(c),byte(d));}
DEVICE float4 texture(cudaTextureObject_t volume,V p){return tex3D<float4>(volume,p.x,p.y,p.z);}
DEVICE V cell(int x,int y,int z,int n,int depth)
{
    return {(x+.5f)/n,(y+.5f)/n,(z+.5f)/depth};
}

// Allow hardware linear filtering between adjacent density or light samples.
template<class T> class Field
{
    cudaArray_t store=nullptr;
public:
    cudaTextureObject_t read=0;
    cudaSurfaceObject_t write=0;
    Field(int width,int height,int depth,bool wrap=false)
    {
        const auto desc=cudaCreateChannelDesc<T>();
        CUDA(cudaMalloc3DArray(&store,&desc,make_cudaExtent(width,height,depth),cudaArraySurfaceLoadStore));
        cudaResourceDesc resource{};
        resource.resType=cudaResourceTypeArray;
        resource.res.array.array=store;
        CUDA(cudaCreateSurfaceObject(&write,&resource));
        cudaTextureDesc tex{};
        for(int i=0;i<3;i++)
            tex.addressMode[i]=wrap?cudaAddressModeWrap:cudaAddressModeBorder;
        tex.filterMode=cudaFilterModeLinear;
        tex.readMode=cudaReadModeNormalizedFloat;
        tex.normalizedCoords=1;
        CUDA(cudaCreateTextureObject(&read,&resource,&tex,nullptr));
    }
    Field(const Field&)=delete;
    Field& operator=(const Field&)=delete;
    ~Field()
    {
        cudaDestroyTextureObject(read);
        cudaDestroySurfaceObject(write);
        cudaFreeArray(store);
    }
};

template<class T> class Buffer
{
public:
    T* device;
    size_t bytes;
    explicit Buffer(size_t size):bytes(sizeof(T)*size){CUDA(cudaMalloc(&device,bytes));}
    Buffer(const Buffer&)=delete;
    Buffer& operator=(const Buffer&)=delete;
    void send(const T* data){CUDA(cudaMemcpy(device,data,bytes,cudaMemcpyHostToDevice));}
    void receive(T* data) const {CUDA(cudaMemcpy(data,device,bytes,cudaMemcpyDeviceToHost));}
    ~Buffer(){cudaFree(device);}
};

inline void mark(const char *stage)
{
    CUDA(cudaGetLastError());
    CUDA(cudaDeviceSynchronize());
    using Clock=std::chrono::steady_clock;
    static auto previous=Clock::now();
    auto now=Clock::now();
    double elapsed=std::chrono::duration<double>(now-previous).count();
    std::printf("%-24s %7.3f seconds\n",stage,elapsed);
    std::fflush(stdout);
    previous=now;
}

DEVICE unsigned int scramble(unsigned int x)
{
    x^=x>>16;
    x*=0x7feb352du;
    x^=x>>15;
    x*=0x846ca68bu;
    return x^(x>>16);
}
DEVICE float signedNoise(unsigned int x)
{
    return float(scramble(x)>>8)*(1.f/8388608.f)-1.f;
}
DEVICE unsigned int lattice(int x,int y,int z,int period)
{
    int mask=period-1;
    return unsigned((x&mask)+(y&mask)*period+(z&mask)*period*period);
}
DEVICE float noise(V u,int period,unsigned int key)
{
    V p=u*float(period);
    int a=int(floorf(p.x)),b=int(floorf(p.y)),c=int(floorf(p.z));
    float x=smooth(p.x-a),y=smooth(p.y-b),z=smooth(p.z-c);
    float layers[2];
    #pragma unroll
    for(int k=0;k<2;++k)
    {
        float v[2];
        #pragma unroll
        for(int j=0;j<2;++j)
        {
            float f=signedNoise(lattice(a,b+j,c+k,period)+key);
            float g=signedNoise(lattice(a+1,b+j,c+k,period)+key);
            v[j]=mix(f,g,x);
        }
        layers[k]=mix(v[0],v[1],y);
    }
    return mix(layers[0],layers[1],z);
}
DEVICE float cellular(V u,int period)
{
    V p=u*float(period);
    int a=int(floorf(p.x)),b=int(floorf(p.y)),c=int(floorf(p.z));
    float d=2.f;
    for(int k=c-1;k<=c+1;++k)for(int j=b-1;j<=b+1;++j)for(int i=a-1;i<=a+1;++i)
    {
        unsigned int key=lattice(i,j,k,period)*3u+7249u;
        V delta=vec(i+.5f,j+.5f,k+.5f)+
          vec(signedNoise(key),signedNoise(key+1),signedNoise(key+2))*.471f-p;
        d=fminf(d,dot(delta,delta));
    }
    return sqrtf(d);
}

__global__ void turbulence(cudaSurfaceObject_t target,int size)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    int z=blockIdx.z*blockDim.z+threadIdx.z;
    if(x>=size||y>=size||z>=size)return;
    V p=cell(x,y,z,size,size);
    float abc[3];
    for(int j=0;j<3;++j)
    {
        unsigned key=173953u*(j+1);
        abc[j]=.5f+.416f*noise(p,8,key)+.203f*noise(p,16,key+15161u)+.089f*noise(p,32,key+23714u);
    }
    float billow=1.063f-.673f*cellular(p,8)-.304f*cellular(p,16)-.143f*cellular(p,32);
    surf3Dwrite(pack(abc[0],abc[1],abc[2],billow),target,x*sizeof(uchar4),y,z);
}
}
