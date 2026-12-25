// A single impulse into a rotating column of air. Use a periodic volume,
// MacCormack advection with a local limiter, then project the three velocity
// components into the divergence-free subspace with a spectral pressure solve.
// Integrate along two perpendicular sight lines, storing both column opacity
// and direct light. At runtime the broom seeds either view on each side of its
// path. Only the packed 64-frame texture goes in the shipping game.
#include <cuda_runtime.h>
#include <cufft.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
namespace {
constexpr int N=192, M=N*N*N, Q=N/2+1, H=Q*N*N, B=192, F=64;
constexpr float dt=.579f;
void check(int code,const char* op) {
    if(code){std::fprintf(stderr,"%s failed with %d\n",op,code);std::exit(2);}
}
#define GPU(OP) check((OP),#OP)
using cell=float4;
__device__ cell operator+(cell a,cell b){return {a.x+b.x,a.y+b.y,a.z+b.z,a.w+b.w};}
__device__ cell operator-(cell a,cell b){return {a.x-b.x,a.y-b.y,a.z-b.z,a.w-b.w};}
__device__ cell operator*(cell a,float b){return {a.x*b,a.y*b,a.z*b,a.w*b};}
__device__ cell lo(cell a,cell b){return {fminf(a.x,b.x),fminf(a.y,b.y),fminf(a.z,b.z),fminf(a.w,b.w)};}
__device__ cell hi(cell a,cell b){return {fmaxf(a.x,b.x),fmaxf(a.y,b.y),fmaxf(a.z,b.z),fmaxf(a.w,b.w)};}
__device__ int wrap(int i){return i<0?i+N:i>=N?i-N:i;}
__device__ int address(int x,int y,int z){return wrap(x)+N*(wrap(y)+N*wrap(z));}
__device__ cell coord(int i){return {float(i%N),float((i/N)%N),float(i/(N*N)),0.f};}
__device__ cell mix(cell a,cell b,float t){return a+(b-a)*t;}

template <bool limit=false>
__device__ cell sample(const cell *f,cell a,cell correction={}){
    int x=__float2int_rd(a.x),y=__float2int_rd(a.y),z=__float2int_rd(a.z);
    float u=a.x-x,v=a.y-y,w=a.z-z;
    cell p[8];
    #pragma unroll
    for(int i=0;i<8;++i)p[i]=f[address(x+(i&1),y+((i>>1)&1),z+(i>>2))];
    cell b=mix(mix(mix(p[0],p[1],u),mix(p[2],p[3],u),v),
               mix(mix(p[4],p[5],u),mix(p[6],p[7],u),v),w);
    if constexpr(limit){
        cell l=p[0],h=p[0];
        #pragma unroll
        for(int i=1;i<8;++i){l=lo(l,p[i]);h=hi(h,p[i]);}
        b=lo(h,hi(l,b+correction));
    }
    return b;
}

__device__ float sq(float a){return a*a;}
__global__ void seed(cell *field){
    int i=blockIdx.x*B+threadIdx.x;
    cell p=coord(i);
    float x=p.x-.411f*N,y=p.y-.516f*N,z=p.z-.369f*N;
    float a=0,b=0,c=0;
    // Sum waves with different lengths and independent phases. The
    // subsequent projection removes the longitudinal components.
    #pragma unroll 1
    for(int k=0;k<21;k++){
        float r=.081f*exp2f(k*.207f);
        float s=x*cosf(k*1.81f)+y*sinf(k*.93f)+z*cosf(k*3.72f);
        float d=r*s+2.31f*k;
        float t=.265f*exp2f(-.107f*k);
        a+=t*sinf(d);
        b+=t*sinf(1.41f*d+.73f);
        c+=t*cosf(.891f*d+1.27f);
    }
    float lateral=x-.42f*z;
    float mask=expf(-sq(lateral/19.5f)-sq(y/24.7f)-sq(z/23.f));
    float wide=expf(-sq(x/49.f)-sq(y/52.f)-sq(z/46.f));
    float mass=expf(-sq((x+5.f*a)/20.f)-sq((y+6.f*b)/25.f)-sq((z+5.f*c)/14.f));
    cell v={(1.32f+.72f*b)*mask+1.48f*wide*a,
            -.034f*lateral*mask+1.38f*wide*b,
            (2.62f+.31f*c)*mask+1.27f*wide*c,
            mass*fmaxf(.03f,.854f+.373f*a+.334f*b)};
    field[i]=v;
}
__global__ void predict(const cell *old,cell *pass){
    int i=blockIdx.x*B+threadIdx.x;
    cell p=coord(i);
    cell v=sample(old,p-old[i]*(.5f*dt));
    pass[i]=sample(old,p-v*dt);
}
__global__ void advect(const cell *old,const cell *pass,cell *next){
    int i=blockIdx.x*B+threadIdx.x;
    cell p=coord(i);
    cell before=sample(old,p-old[i]*(.5f*dt));
    cell after=sample(old,p+old[i]*(.5f*dt));
    cell back=sample(pass,p+after*dt);
    cell v=sample<true>(old,p-before*dt,(old[i]-back)*.5f);
    v.z+=dt*.0036f*v.w;
    v.w*=.9993f;
    next[i]=v;
}
__global__ void split(const cell *wind,float *components){
    int i=blockIdx.x*B+threadIdx.x;
    cell v=wind[i];
    components[i]=v.x;
    components[i+M]=v.y;
    components[i+M*2]=v.z;
}
__device__ int frequency(int i){return i==N/2?0:i>N/2?i-N:i;}
__global__ void pressure(float2 *f){
    int i=blockIdx.x*B+threadIdx.x;
    int x=i%Q,y=(i/Q)%N,z=i/(Q*N);
    float a=frequency(x),b=frequency(y),c=frequency(z);
    float k=a*a+b*b+c*c;
    float inv=1.f/fmaxf(1.f,k);
    float2 u=f[i],v=f[i+H],w=f[i+H*2];
    float2 potential={(a*u.x+b*v.x+c*w.x)*inv,(a*u.y+b*v.y+c*w.y)*inv};
    // Remove unresolved alternating modes and apply weak viscosity
    // without losing the small curls at the edge of the jet.
    float scale=(x==N/2 || y==N/2 || z==N/2 || !k)?0.f:expf(-.0000284f*k)/M;
    f[i]={(u.x-a*potential.x)*scale,(u.y-a*potential.y)*scale};
    f[i+H]={(v.x-b*potential.x)*scale,(v.y-b*potential.y)*scale};
    f[i+H*2]={(w.x-c*potential.x)*scale,(w.y-c*potential.y)*scale};
}
__global__ void combine(cell *wind,const float *components){
    int i=blockIdx.x*B+threadIdx.x;
    wind[i]=make_float4(components[i],components[i+M],components[i+M*2],wind[i].w);
}
__global__ void integrate(const cell *field,uchar4 *tiles,int frame){
    int p=blockIdx.x*B+threadIdx.x;
    int x=p%N,z=N-1-p/N;
    unsigned char color[4];
    for(int aspect=0;aspect<2;++aspect){
        float opacity=0,light=0;
        for(int y=0;y<N;++y){
            int i=aspect?address(N-1-y,x,z):address(x,y,z);
            float rho=field[i].w;
            if(rho<.00036f)continue;
            float tau=0;
            int sx=aspect?N-1-y:x,sy=aspect?x:y;
            for(int q=1;q<=23 && z+q*3<N;++q)
                tau+=field[address(sx-q*2,sy-q,z+q*3)].w;
            float g=(1.f-opacity)*(1.f-expf(-.087f*rho));
            light+=g*expf(-.246f*tau);
            opacity+=g;
        }
        color[2*aspect]=__float2uint_rn(fminf(1.f,opacity)*255.f);
        color[2*aspect+1]=__float2uint_rn(fminf(1.f,light)*255.f);
    }
    tiles[frame*N*N+p]=make_uchar4(color[0],color[1],color[2],color[3]);
}
}

int main(int argc,char**argv){
    if(argc!=2){std::fprintf(stderr,"Usage: spindrift output.raw\n");return 1;}
    cell *old,*pass,*next;
    float *values;
    float2 *transforms;
    uchar4 *tiles;
    for(cell **field:{&old,&pass,&next})GPU(cudaMalloc(field,sizeof(cell)*M));
    GPU(cudaMalloc(&values,sizeof(float)*3*M));
    GPU(cudaMalloc(&transforms,sizeof(float2)*3*H));
    GPU(cudaMalloc(&tiles,sizeof(uchar4)*F*N*N));
    cufftHandle forward,inverse;
    int d[]={N,N,N},e[]={N,N,Q};
    GPU(cufftPlanMany(&forward,3,d,d,1,M,e,1,H,CUFFT_R2C,3));
    GPU(cufftPlanMany(&inverse,3,d,e,1,H,d,1,M,CUFFT_C2R,3));
    auto project=[&](cell *v){
        split<<<M/B,B>>>(v,values);
        GPU(cufftExecR2C(forward,values,transforms));
        pressure<<<H/B,B>>>(transforms);
        GPU(cufftExecC2R(inverse,transforms,values));
        combine<<<M/B,B>>>(v,values);
    };
    seed<<<M/B,B>>>(old);
    project(old);
    for(int f=0;f<F;++f){
        integrate<<<N*N/B,B>>>(old,tiles,f);
        if(f+1==F)break;
        for(int k=0;k<2;++k){
            predict<<<M/B,B>>>(old,pass);
            advect<<<M/B,B>>>(old,pass,next);
            project(next);
            std::swap(old,next);
        }
    }
    GPU(cudaGetLastError());
    std::vector<uchar4> out(F*N*N);
    GPU(cudaMemcpy(out.data(),tiles,out.size()*sizeof(uchar4),cudaMemcpyDeviceToHost));
    FILE *file=std::fopen(argv[1],"wb");
    if(!file||std::fwrite(out.data(),sizeof(uchar4),out.size(),file)!=out.size()||std::fclose(file))return 3;
    GPU(cufftDestroy(forward));GPU(cufftDestroy(inverse));
    for(cell *field:{old,pass,next})GPU(cudaFree(field));
    GPU(cudaFree(values));GPU(cudaFree(transforms));GPU(cudaFree(tiles));
    std::printf("Integrated %d projections, %d^3 cells\n",F*2,N);
}
