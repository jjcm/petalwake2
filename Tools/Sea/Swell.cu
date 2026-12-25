// Offline spectral water and shallow sunlight solver. No CUDA dependency
// at runtime. Pack eight real periodic fields into four complex transforms.
#include <cuda_runtime.h>
#include <cufft.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int Cells=240,Frames=128;
constexpr float Patch=28.f,Tau=6.28318530718f,Chop=1.38f,Depth=1.47f;

void checked(int status,const char *call)
{
    if(status) { std::fprintf(stderr,"%s returned status %d\n",call,status);std::exit(2); }
}
#define GPU(CALL) checked((CALL),#CALL)

__device__ float2 pack(float2 z, float2 m)
{
    return make_float2(z.x*m.x-z.y*m.y,z.x*m.y+z.y*m.x);
}

__global__ void phases(const float3 *coeff,float2 *dst,int n,int frame)
{
    int id=blockIdx.x*blockDim.x+threadIdx.x;
    const int extent=n*n;
    if(id>=extent)return;
    float3 a=coeff[id];
    float s,c;
    sincosf(-Tau*a.z*float(frame)/Frames,&s,&c);
    float2 h=pack(make_float2(a.x,a.y),make_float2(c,s));
    int u=id%n,v=id/n;
    float x=(u<n/2?u:u-n)*(Tau/Patch);
    float y=(v<n/2?v:v-n)*(Tau/Patch);
    float inv=Chop*rsqrtf(fmaxf(1.e-7f,x*x+y*y));
    // For each pair A and B, the inverse transform of A + i B
    // stores a real field in each of the two output components.
    dst[id]=pack(h,make_float2(1.f-x*inv,0.f));                 // h, horizontal drift x
    dst[id+extent]=pack(h,make_float2(-x,y*inv));                // drift y, height gradient x
    dst[id+2*extent]=pack(h,make_float2(0.f,y-x*x*inv));        // gradient y, strain xx
    dst[id+3*extent]=pack(h,make_float2(-y*y*inv,-x*y*inv));    // strain yy, xy
}

__device__ int wrap(int i)
{
    return i<0?i+Cells:(i>=Cells?i-Cells:i);
}

__device__ void deposit(float4 *skin,float *light,float u,float v,float4 value)
{
    u-=.5f;v-=.5f;
    int x=__float2int_rd(u), y=__float2int_rd(v);
    u-=x;v-=y;
    #pragma unroll
    for(int j=0;j<4;++j)
    {
        int l=j&1,r=j>>1;
        float w=(l?u:1.f-u)*(r?v:1.f-v);
        int idx=wrap(y+r)*Cells+wrap(x+l);
        if(light)
            atomicAdd(light+idx,w*value.x);
        else
        {
            atomicAdd(&skin[idx].x,w*value.x);
            atomicAdd(&skin[idx].y,w*value.y);
            atomicAdd(&skin[idx].z,w*value.z);
            atomicAdd(&skin[idx].w,w);
        }
    }
}

__global__ void optics(const float2 *state,float4 *skin,float *light,int n)
{
    int id=blockIdx.x*blockDim.x+threadIdx.x;
    int extent=n*n;
    if(id>=extent)return;
    float2 a=state[id],b=state[id+extent],c=state[id+2*extent],d=state[id+3*extent];
    float xx=1.f+c.y, yy=1.f+d.x, xy=d.y;
    float nx=xy*c.x-yy*b.y,ny=xy*b.y-xx*c.x;
    float area=xx*yy-xy*xy;
    float nz=fmaxf(.052f,area);
    float x=(float(id%n)/n+a.y/Patch)*Cells;
    float y=(float(id/n)/n+b.x/Patch)*Cells;
    float sun=.545f*nx-.733f*ny+.407f*nz;
    float inv=rsqrtf(nx*nx+ny*ny+nz*nz);
    nx*=inv;ny*=inv;nz*=inv;
    deposit(skin,nullptr,x,y,make_float4(nx,ny,1.f-area+.94f*a.x,1.f));
    // Refract solar rays from air into water. The unnormalised cross
    // product above supplies projected power per undisturbed patch.
    if(sun<=0.f)return;
    float co=fminf(1.f,sun*inv);
    constexpr float eta=1.f/1.333f;
    float k=eta*co-sqrtf(1.f-eta*eta*(1.f-co*co));
    float tx=-eta*.545f+k*nx,ty=eta*.733f+k*ny,tz=-eta*.407f+k*nz;
    float travel=(Depth+a.x)/(-tz)*(Cells/Patch);
    deposit(nullptr,light,x+tx*travel,y+ty*travel,make_float4(sun/.407f,0.f,0.f,0.f));
}

__device__ unsigned char encode(float a)
{
    return static_cast<unsigned char>(__float2int_rn(__saturatef(a)*255.f));
}

__global__ void resolve(const float4 *skin,const float *light,uchar4 *pixels,int n)
{
    int id=blockIdx.x*blockDim.x+threadIdx.x;
    if(id>=Cells*Cells)return;
    float4 m=skin[id];
    float inv=1.f/fmaxf(.001f,m.w);
    float power=light[id]*(float(Cells*Cells)/(n*n));
    pixels[id]=make_uchar4(encode(.5f+1.44f*m.x*inv),encode(.5f+1.44f*m.y*inv),
                          encode(power/(1.f+power)),encode(.357f+1.23f*m.z*inv));
}
}

int main(int argc,char **argv)
{
    if(argc!=4){std::fprintf(stderr,"Usage: swell resolution spectrum.raw frames.raw\n");return 1;}
    int n=std::atoi(argv[1]);
    if(n!=512 && n!=1024 && n!=2048)return 1;
    int count=n*n, size=Cells*Cells;
    std::vector<float3> coeff(count);
    FILE *input=std::fopen(argv[2],"rb");
    if(!input || std::fread(coeff.data(),sizeof(float3),count,input)!=static_cast<size_t>(count) ||
       std::fgetc(input)!=EOF) return 1;
    std::fclose(input);
    float3 *spec;
    float2 *job;
    float4 *skin;
    float *light;
    uchar4 *pixels;
    GPU(cudaMalloc(&spec,count*sizeof(float3)));
    GPU(cudaMalloc(&job,count*4*sizeof(float2)));
    GPU(cudaMalloc(&skin,size*sizeof(float4)));
    GPU(cudaMalloc(&light,size*sizeof(float)));
    GPU(cudaMalloc(&pixels,size*sizeof(uchar4)));
    GPU(cudaMemcpy(spec,coeff.data(),count*sizeof(float3),cudaMemcpyHostToDevice));
    cufftHandle plan;
    int dims[2]={n,n};
    GPU(cufftPlanMany(&plan,2,dims,nullptr,1,count,nullptr,1,count,CUFFT_C2C,4));
    std::vector<uchar4> result(size);
    FILE *file=std::fopen(argv[3],"wb");
    if(!file)return 1;
    for(int frame=0;frame<Frames;frame++)
    {
        phases<<<(count+255)/256,256>>>(spec,job,n,frame);
        GPU(cudaGetLastError());
        GPU(cufftExecC2C(plan,job,job,CUFFT_INVERSE));
        GPU(cudaMemset(skin,0,size*sizeof(float4)));
        GPU(cudaMemset(light,0,size*sizeof(float)));
        optics<<<(count+255)/256,256>>>(job,skin,light,n);
        GPU(cudaGetLastError());
        resolve<<<(size+255)/256,256>>>(skin,light,pixels,n);
        GPU(cudaGetLastError());
        GPU(cudaMemcpy(result.data(),pixels,size*sizeof(uchar4),cudaMemcpyDeviceToHost));
        if(std::fwrite(result.data(),sizeof(uchar4),size,file)!=static_cast<size_t>(size))return 1;
    }
    if(std::fclose(file)!=0)return 1;
    GPU(cufftDestroy(plan));
    GPU(cudaFree(job));GPU(cudaFree(spec));
    GPU(cudaFree(skin));GPU(cudaFree(light));GPU(cudaFree(pixels));
    std::printf("%d frames, %lld refracted samples\n", Frames,1LL*Frames*count);
    return 0;
}
