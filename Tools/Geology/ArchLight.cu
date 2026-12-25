// Sky occlusion of the arch vertices and ocean below the overhang.
// One source for a C++17 CPU fallback and a separate CUDA build.
// Usage: archlight Arch.raw ArchLight.raw
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#if defined(__CUDACC__)
#include <cuda_runtime.h>
#define LOCAL __device__ __forceinline__
#else
#define LOCAL inline
#endif

namespace {
struct Info
{
    int nx,ny,nz,count,x0,y0,w,h;
    float z0,v0,u0,dx,cx,cy,a,b,lightX,lightY;
};

struct P
{
    float z,v,u;
    LOCAL P operator+(P q) const {return {z+q.z,v+q.v,u+q.u};}
    LOCAL P operator*(float x) const {return {z*x,v*x,u*x};}
    LOCAL float dot(P q) const {return z*q.z+v*q.v+u*q.u;}
    LOCAL P cross(P q) const {return {v*q.u-u*q.v,u*q.z-z*q.u,z*q.v-v*q.z};}
    LOCAL P unit() const {return *this*(1.f/sqrtf(fmaxf(1.e-20f,dot(*this))));}
};
struct Vertex {P p,n;};
struct Light {uint8_t sky,shadow;};
static_assert(sizeof(Vertex)==24 && sizeof(Info)==72 && sizeof(Light)==2);
LOCAL float mix(float a,float b,float f){return a+(b-a)*f;}
LOCAL float sat(float x){return fminf(1.f,fmaxf(0.f,x));}
LOCAL uint8_t byte(float x){return uint8_t(.5f+255.f*sat(x));}
LOCAL float hash(int i)
{
    uint32_t a=uint32_t(i)*0xd205def3u;
    a^=a>>15;a*=0x85278ecbu;a^=a>>13;a*=0x8be03f9bu;a^=a>>16;
    return (a>>8)*(1.f/16777216.f);
}

struct Survey
{
    Info t;
    const uint8_t* sdf;
    const Vertex* vertices;
    LOCAL float cell(int i,float x,float y) const
    {
        return mix(mix(sdf[i],sdf[i+1],x),mix(sdf[i+t.nx],sdf[i+t.nx+1],x),y);
    }
    LOCAL float distance(P p) const
    {
        float u=(p.u-t.u0)/t.dx,v=(p.v-t.v0)/t.dx,z=(p.z-t.z0)/t.dx;
        int x=int(u),y=int(v),h=int(z);
        int i=(h*t.ny+y)*t.nx+x;
        return (mix(cell(i,u-x,v-y),cell(i+t.nx*t.ny,u-x,v-y),z-h)-128.f)*.125f;
    }
    LOCAL bool clip(float o,float dir,float low,float high,float &nearby,float &far) const
    {
        if(fabsf(dir)<1.e-6f)return o>=low && o<=high;
        float a=(low-o)/dir,b=(high-o)/dir;
        nearby=fmaxf(nearby,fminf(a,b));
        far=fminf(far,fmaxf(a,b));
        return nearby<far;
    }
    // Stop at the actual roof or either pillar. The gap between them
    // transmits the low sun even under an apparently continuous skyline.
    LOCAL float occluded(P p,P ray,float start,float span) const
    {
        float a=start,b=span;
        if(!clip(p.u,ray.u,t.u0+.015f,-t.u0-.015f,a,b)||
           !clip(p.v,ray.v,t.v0+.015f,-t.v0-.015f,a,b)||
           !clip(p.z,ray.z,t.z0+.015f,t.z0+(t.nz-1)*t.dx-.015f,a,b))return 0.f;
        for(int j=0;j<116&&a<b;j++)
        {
            float d=distance(p+ray*a);
            if(d<.071f)return 1.f;
            a+=fmaxf(.147f,.813f*d);
        }
        return 0.f;
    }
    LOCAL Light render(int id) const
    {
        bool water=id>=t.count;
        P p,n;
        if(water)
        {
            int k=id-t.count;
            float x=t.x0-t.cx+(k%t.w+.5f)*.5f;
            float y=t.y0-t.cy+(k/t.w+.5f)*.5f;
            p={.08f,x*t.a+y*t.b,y*t.a-x*t.b};
            n={1.f,0.f,0.f};
        }
        else
        {
            n=vertices[id].n;
            p=vertices[id].p+n*.361f;
        }
        P basis=fabsf(n.z)<.823f?P{1.f,0.f,0.f}:P{0.f,1.f,0.f};
        P u=n.cross(basis).unit(),v=n.cross(u);
        float angle=6.2831853f*hash(id);
        float shade=0.f;
        int count=water?128:96;
        for(int k=0;k<count;k++)
        {
            float r2=(k+.5f)/count;
            float a=angle+2.39996323f*k;
            P d=n*sqrtf(1.f-r2)+(u*cosf(a)+v*sinf(a))*sqrtf(r2);
            shade+=occluded(p,d,.155f,water?116.f:71.f);
        }
        P dir={.4452287f,t.lightX*t.a+t.lightY*t.b,t.lightY*t.a-t.lightX*t.b};
        P az={0.f,-dir.u,dir.v};
        P elev={1.f,0.f,0.f};
        float shadow=0.f;
        for(int k=0;k<13;++k)
        {
            float a=angle+2.39996323f*k;
            float r=.0151f*sqrtf(k/12.f);
            P light=dir+az*(r*cosf(a))+elev*(r*sinf(a));
            shadow+=occluded(p,light,.16f,240.f);
        }
        return {byte(shade/count),byte(shadow/13.f)};
    }
};
#if defined(__CUDACC__)
__global__ void compute(Survey grid,Light* light,int n)
{
    int i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i<n)light[i]=grid.render(i);
}
void check(cudaError_t code)
{
    if(code!=cudaSuccess){std::fprintf(stderr,"%s\n",cudaGetErrorString(code));std::exit(2);}
}
template<class T> T* alloc(size_t n)
{
    T* ptr=nullptr;
    check(cudaMallocManaged(&ptr,sizeof(T)*n));
    return ptr;
}
#else
template<class T> T* alloc(size_t n){return new T[n];}
#endif
}

int main(int argc,char** argv)
{
    if(argc!=3)return 1;
    auto start=std::chrono::steady_clock::now();
    Info t{};
    FILE* f=std::fopen(argv[1],"rb");
    if(!f||std::fread(&t,sizeof(t),1,f)!=1||t.nx!=345||t.ny!=185||t.nz!=197||
       t.count<=0||t.count>1500000||t.w!=704||t.h!=784||t.dx!=.5f)return 3;
    int cells=t.nx*t.ny*t.nz;
    uint8_t *field=alloc<uint8_t>(cells);
    Vertex *verts=alloc<Vertex>(t.count);
    if(std::fread(field,1,cells,f)!=size_t(cells)||std::fread(verts,sizeof(Vertex),t.count,f)!=size_t(t.count))return 4;
    std::fclose(f);
    Survey g{t,field,verts};
    int n=t.count+t.w*t.h;
    Light *data=alloc<Light>(n);
#if defined(__CUDACC__)
    compute<<<(n+255)/256,256>>>(g,data,n);
    check(cudaDeviceSynchronize());
#else
    unsigned int workers=std::min(18u,std::max(1u,std::thread::hardware_concurrency()));
    std::vector<std::thread> threads;
    for(unsigned int j=0;j<workers;j++)threads.emplace_back([&g,j,workers,n,data](){
        for(int base=256*j;base<n;base+=256*workers)
            for(int i=base;i<std::min(n,base+256);i++)data[i]=g.render(i);
    });
    for(auto& th:threads)th.join();
#endif
    f=std::fopen(argv[2],"wb");
    int header[3]={t.count,t.w,t.h};
    if(!f||std::fwrite(header,4,3,f)!=3||std::fwrite(data,sizeof(Light),n,f)!=size_t(n)||std::fclose(f)!=0)return 5;
    std::printf("Arch: %d vertices, %d half-metre sea cells in %.3f s\n",t.count,n-t.count,
        std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
#if defined(__CUDACC__)
    check(cudaFree(field)); check(cudaFree(verts)); check(cudaFree(data));
#else
    delete[] field;delete[] verts;delete[] data;
#endif
}
