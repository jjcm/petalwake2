// Petalwake. Offline alpine erosion, talus transport and terrain lighting.
// Both execution paths below use the same units, stencil and source data.
// CUDA: nvcc -O3 -std=c++17 -arch=native Weather.cu -o weather
// CPU: c++ -x c++ -std=c++17 -O3 -pthread Weather.cu -o weather
// Usage: weather <heights.raw> <output.dat> <spacing in metres>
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
#define PASS(name, ...) __global__ void name(Grid g, __VA_ARGS__) { \
 int i=blockIdx.x*blockDim.x+threadIdx.x; if(i>=g.width*g.width)return;
#define RUN(name, ...) name<<<(g.area()+255)/256,256>>>(g,__VA_ARGS__); checked(cudaGetLastError())
#else
#define LOCAL inline
#define PASS(name, ...) void name(Grid g, int i, __VA_ARGS__) {
#define RUN(name, ...) parallel(g.area(),[&](int i){name(g,i,__VA_ARGS__);})
#endif

LOCAL float clip(float a,float b,float c){return fminf(c,fmaxf(b,a));}
LOCAL float sat(float x){return clip(x,0.f,1.f);}
LOCAL float mix(float a,float b,float t){return a+(b-a)*t;}
LOCAL float hermite(float t){return t*t*(3.f-2.f*t);}
LOCAL float sm(float a,float b,float t){return hermite(sat((t-a)/(b-a)));}
LOCAL float sq(float x){return x*x;}
LOCAL float dist(float x,float y){return sqrtf(x*x+y*y);}
LOCAL float hash(int x,int y)
{
    uint32_t a=uint32_t(x)*0xd205def3u+uint32_t(y)*0x5f6ec329u;
    a^=a>>15;a*=0x85278ecbu;a^=a>>13;a*=0x8be03f9bu;a^=a>>16;
    return (a>>8)*(1.f/8388608.f)-1.f;
}
LOCAL float noise(float x,float y,float d)
{
    x=x/d;y=y/d;
    int a=int(floorf(x)),b=int(floorf(y));
    float u=hermite(x-a),v=hermite(y-b);
    return mix(mix(hash(a,b),hash(a+1,b),u),mix(hash(a,b+1),hash(a+1,b+1),u),v);
}

// Two closest fracture centres in the horizontal plane. Their bisector
// opens a vertical gully. Roughness displaces the same faces near the toes.
struct Joint
{
    float gap,tilt,offset;
};
LOCAL Joint cleave(float x,float y,float d)
{
    x=x/d;y=y/d;
    int a=int(floorf(x)),b=int(floorf(y));
    float first=10.f,other=10.f,offset=0.f,tilt=0.f;
    for(int j=b-1;j<=b+1;j++)for(int k=a-1;k<=a+1;k++)
    {
        float u=x-k-.5f-.401f*hash(k,j),v=y-j-.5f-.401f*hash(j+197,k+81);
        float radius=u*u+v*v;
        if(radius<first)
        {
            other=first;
            first=radius;
            offset=hash(k+551,j-203);
            tilt=u*.731f-v*.519f;
        }
        else other=fminf(other,radius);
    }
    float r=sqrtf(first),s=sqrtf(other);
    float border=sm(.034f,.34f,s-r);
    return {s-r,tilt*border,offset*border};
}

struct Grid
{
    int width,step;
    constexpr int area()const{return width*width;}
    LOCAL int offset(int x,int y)const
    {
        x=x<0?0:(x>=width?width-1:x);
        y=y<0?0:(y>=width?width-1:y);
        return y*width+x;
    }
    LOCAL float at(const float *h,int x,int y)const{return h[offset(x,y)];}
    LOCAL float sample(const float *h,float x,float y)const
    {
        int a=int(floorf(x)),b=int(floorf(y));
        return mix(mix(at(h,a,b),at(h,a+1,b),x-a),mix(at(h,a,b+1),at(h,a+1,b+1),x-a),y-b);
    }
    LOCAL float grade(const float *h,int x,int y,int n)const
    {
        return dist(at(h,x+n,y)-at(h,x-n,y),at(h,x,y+n)-at(h,x,y-n))/(2.f*n*step);
    }
    LOCAL float deviation(const float *h,int x,int y,int n)const
    {
        float axial=at(h,x+n,y)+at(h,x-n,y)+at(h,x,y+n)+at(h,x,y-n);
        float diagonal=at(h,x+n,y+n)+at(h,x-n,y+n)+at(h,x+n,y-n)+at(h,x-n,y-n);
        return at(h,x,y)-axial*.157f-diagonal*.093f;
    }
};

struct Rock
{
    float cut,hard,scale,grade;
};
struct Light
{
    float surface,shadow,occlusion,runoff;
};

// Keep the river beds, house foundations and their approach corridors
// on the original surface. The distant range shares its entire inner seam.
LOCAL float weight(float x,float y,float h,int step)
{
    float edge=fmaxf(fabsf(x),fabsf(y));
    if(step>2)
        return sm(2579.f,3031.f,edge)*sm(8191.f,7060.f,edge)*sm(14.f,202.f,h);
    float upland=sm(339.f,619.f,fabsf(y));
    float west=sm(-1242.f,-1730.f,x)*sm(131.f,337.f,fabsf(y-.08f*x));
    float river=98.f*sinf(.006f*x)+48.f*sinf(.0123f*x+.8f)+.08f*x;
    float gorge=-91.f+65.f*sinf(.0072f*y)-.185f*y+19.f*sinf(.024f*y);
    float tributary=sm(80.f,211.f,y)*sm(861.f,693.f,y)*sm(174.f,48.f,fabsf(x-gorge));
    float cirque=sm(214.f,99.f,dist(x+327.f,(y-700.f)*1.38f));
    float pass=sm(87.f,211.f,dist(x+684.f,y+876.f));
    float village=sm(98.f,233.f,dist(x-477.f,y-426.f));
    float crest=sm(1001.f,670.f,x)*sm(114.f,281.f,h)*sm(2523.f,2238.f,edge);
    return fmaxf(upland,west)*pass*village*crest*sm(167.f,258.f,fabsf(y-river))*
           (1.f-fmaxf(tributary,cirque));
}

PASS(beds,const float *original,float *height,Rock *rock)
    int col=i%g.width,row=i/g.width;
    float x=(col-g.width/2)*g.step,y=(row-g.width/2)*g.step,z=original[i];
    float mask=weight(x,y,z,g.step);
    float grade=g.grade(original,col,row,3);
    if(g.step==2 && y< -870.f && y> -1623.f && x> -610.f && x<598.f)
    {
        // Fine sediment fills the joints on the floor of the upper
        // cirque. Let the exposed rock above keep its angular ribs.
        float hollow=sm(-610.f,-307.f,x)*sm(598.f,292.f,x)*
            sm(-1623.f,-1340.f,y)*sm(-870.f,-1015.f,y);
        float bench=sm(704.f,533.f,z)*sm(1.62f,.371f,grade);
        float basin=sm(-415.f,-232.f,x)*sm(164.f,24.f,x)*
            sm(-1367.f,-1252.f,y)*sm(-942.f,-1014.f,y);
        float bank=sm(565.f,538.f,z);
        mask*=1.f-fmaxf(hollow*(.36f+.438f*bench),basin*bank*.924f);
    }
    float strength=mask*(.22f+.78f*sm(.125f,1.21f,grade));
    height[i]=z;
    rock[i]={strength,.64f,0.f,grade};
    if(mask<.0001f)return;
    bool far=g.step>2;
    float u=far?3.93f:1.f;
    float a=x/u,b=y/u,c=z/(far?2.6f:1.f);
    // Regional stress, bedding dip and offset blocks. Artefacts from
    // uniform banding are avoided by gradually changing the strike.
    float k=noise(a,b,213.f);
    float bend=noise(b+.082f*c,a-.17f*c,79.f);
    float skew=noise(a+.075f*c,b-.23f*c,27.f);
    float shift=noise(a-.21f*c,b-.14f*c,9.2f);
    float axis=.183f+.341f*k;
    float ex=.836f*a+.549f*b+axis*c+5.46f*bend+1.73f*skew+.43f*shift;
    float ey=.836f*b-.549f*a-.107f*c+3.86f*k+2.01f*skew;
    Joint wide=cleave(ex,ey*.683f,87.7f);
    Joint small=cleave(ey+.16f*ex,-ex+.33f*ey,25.1f);
    float soft=(1.f-sm(.019f,.237f,wide.gap))*(.68f+.32f*bend);
    float split=1.f-sm(.025f,.187f,small.gap);
    float hard=sat(.67f+.28f*wide.offset+.196f*skew+.153f*small.offset-.37f*soft-.269f*split);
    float layer=c+.114f*b-.087f*a+11.23f*k+3.42f*bend+1.18f*skew+.57f*shift;
    float course=layer/34.82f+.143f*sinf(layer*.086f+b*.048f)-.19f*bend;
    float phase=course-floorf(course);
    float step=sm(.24f,.85f,phase)-phase;
    // Give the compressed, high shoulders broken ribs and an
    // asymmetric face. Keep the original summits intelligible.
    float scarp=sm(.29f,1.6f,grade);
    float edge=g.deviation(original,col,row,far?5:17);
    float crest=clip(edge,-26.f,34.f)*.294f+sm(9.f,44.f,edge)*8.74f;
    float summit=sm(587.f,882.f,z);
    float slab=8.6f*wide.offset+10.83f*wide.tilt-18.3f*soft+4.8f*small.tilt-3.86f*split;
    float breaks=slab+step*(6.76f+12.f*hard)*(.56f+.44f*scarp)+2.95f*skew+1.65f*shift;
    float lift=summit*(10.8f+14.83f*k+11.7f*bend);
    if(far)
    {
        // The unplayable cirques can be much taller. Continue the
        // measured watershed divides and retain the low shipping lanes.
        float shoulder=sm(369.f,738.f,z);
        lift+=shoulder*(.24f*fmaxf(0.f,z-211.f)+24.f*k);
        // Preserve the soft profiles of the far spurs. At 16 m per
        // sample an outcrop the size of a house is a texture detail.
        crest*=.52f+.41f*scarp;
    }
    float amplitude=(far?.486f+.436f*scarp:1.f)*(.74f+.41f*scarp);
    rock[i]={strength,hard,amplitude,grade};
    height[i]=z+mask*(lift+crest)+amplitude*strength*breaks;
}

// Each cell directs water to one or more of its eight neighbours. Compute
// the normalising factor first, then gather rather than doing unordered
// atomic writes. This gives a stable result independent of the thread order.
LOCAL float gradientWeight(float dz,int a,int b)
{
    float fall=fmaxf(0.f,dz)*(a*b!=0?.70710678f:1.f);
    return fall*fall;
}
PASS(slope,const float *height,float *inv,float *rain)
    int x=i%g.width,y=i/g.width;
    float total=0.f;
    for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++)
        total+=gradientWeight(height[i]-g.at(height,x+a,y+b),a,b);
    inv[i]=1.f/fmaxf(total,.00034f);
    rain[i]=1.f;
}
PASS(watershed,const float *height,const float *inv,const float *rain,float *output)
    int x=i%g.width,y=i/g.width;
    float total=1.f;
    for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++)
    {
        int j=g.offset(x+a,y+b);
        total+=.987f*gradientWeight(height[j]-height[i],a,b)*rain[j]*inv[j];
    }
    output[i]=fminf(total,2037.f);
}
PASS(erode,const float *rain,const Rock *rock,float *height,float *channels)
    int x=i%g.width,y=i/g.width;
    Rock r=rock[i];
    float flux=0.f,local=0.f;
    for(int a=-2;a<=2;a++)for(int b=-2;b<=2;b++)
    {
        float flow=logf(g.at(rain,x+a,y+b));
        float w=expf(-.381f*float(a*a+b*b));
        flux+=flow*w;
        local+=w;
    }
    float path=sm(.34f,3.91f,.451f*logf(rain[i])+.549f*flux/local);
    float fan=sm(.782f,2.92f,flux/local);
    float loam=sm(.871f,.209f,r.grade);
    float rate=r.scale*r.cut;
    float removed=(6.82f-3.53f*r.hard)*(.34f+.66f*sm(.04f,1.53f,r.grade));
    float retained=1.24f*loam*fan;
    height[i]+=rate*(retained-path*removed);
    channels[i]=r.cut*sat(.594f*path+.591f*fan);
}

// Relax the unstable part of the slope. A sound bed can hold a much
// steeper face than fractured talus can. The two cells of a moving edge
// see the same threshold and gain and lose the same volume.
PASS(slip,const float *height,const float *original,const Rock *rock,float *next)
    int x=i%g.width,y=i/g.width;
    Rock r=rock[i];
    float z=height[i],loss=0.f;
    if(r.cut>.000001f)
    {
        for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++)
        {
            if(a==0&&b==0)continue;
            int j=g.offset(x+a,y+b);
            float d=g.step*(a*b?1.414214f:1.f);
            float solid=r.hard+rock[j].hard;
            float base=fabsf(original[j]-original[i]);
            float angle=(.735f+.49f*solid*solid)*d;
            float threshold=fmaxf(angle,.857f*base)+.159f*d;
            float active=sat(5.74f*fminf(r.cut,rock[j].cut));
            float spread=.103f*active;
            float diff=z-height[j];
            loss+=copysignf(fmaxf(0.f,fabsf(diff)-threshold)*spread,diff);
        }
    }
    next[i]=z-loss;
}

// Remove only unsupported single-cell teeth. A high wall with a
// continuous plateau behind it is left intact.
PASS(despeckle,const float *height,const Rock *rock,float *next)
    int x=i%g.width,y=i/g.width;
    float l=g.at(height,x-1,y),r=g.at(height,x+1,y),b=g.at(height,x,y-1),t=g.at(height,x,y+1);
    float lim=g.step>2?11.4f:3.05f;
    float ceiling=fminf(fmaxf(l,r),fmaxf(b,t))+lim;
    float floor=fmaxf(fminf(l,r),fminf(b,t))-lim;
    float z=height[i];
    next[i]=z+sat(7.46f*rock[i].cut)*.783f*(fmaxf(0.f,floor-z)-fmaxf(0.f,z-ceiling));
}

// Integrate the visible sky above the local tangent plane in 48 radial
// sections. Sample a soft sun separately around the game light direction.
// The line-of-sight clip keeps edges of the survey independent.
LOCAL float horizon(Grid g,const float *z,int x,int y,float cs,float sn,float reach)
{
    float ground=g.at(z,x,y);
    float high=-82.f;
    float d=1.07f;
    for(int k=0;k<55;k++)
    {
        float u=x+cs*d,v=y+sn*d;
        if(u<0.f||u>g.width-1||v<0.f||v>g.width-1||d>reach)break;
        high=fmaxf(high,(g.sample(z,u,v)-ground-.158f)/(g.step*d));
        d=d*1.115f+.538f;
    }
    return high;
}
PASS(bake,const float *z,const float *channels,Light *out)
    int x=i%g.width,y=i/g.width;
    float h=z[i];
    float rise=(g.at(z,x+1,y)-g.at(z,x-1,y))/(2.f*g.step);
    float run=(g.at(z,x,y+1)-g.at(z,x,y-1))/(2.f*g.step);
    float reach=(g.step>2?3700.f:2130.f)/g.step;
    float jitter=.0593f*hash(x,y);
    float sky=0.f,total=0.f;
    for(int k=0;k<48;k++)
    {
        float a=k*.130899694f+jitter;
        float cs=cosf(a),sn=sinf(a);
        float base=rise*cs+run*sn;
        float above=horizon(g,z,x,y,cs,sn,reach*.39f);
        // At this azimuth, project the visible arc onto the tangent
        // plane. Integrate cosine over the hemisphere analytically.
        float lower=atanf(base);
        float top=fmaxf(lower,atanf(above));
        float exposed=.5f*sq(cosf(lower))-base*(.78539816f-.5f*lower-.25f*sinf(2.f*lower));
        float free=.5f*sq(cosf(top))-base*(.78539816f-.5f*top-.25f*sinf(2.f*top));
        sky+=free;
        total+=exposed;
    }
    float sun=0.f;
    for(int k=0;k<17;k++)
    {
        float beam=(k-8.f)/8.5f;
        float a=-.93200582f+.0151f*beam;
        float skyline=horizon(g,z,x,y,cosf(a),sinf(a),reach);
        float blur=.033f*sqrtf(1.f-beam*beam)+.017f;
        sun+=sm(.445229f-blur,.445229f+blur,skyline);
    }
    out[i]={h,sat(sun/17.f),sat(1.f-sky/fmaxf(.001f,total)),channels[i]};
}

#if defined(__CUDACC__)
void checked(cudaError_t rc)
{
    if(rc!=cudaSuccess)
    {
        fprintf(stderr,"CUDA error: %s\n",cudaGetErrorString(rc));
        std::exit(3);
    }
}
template<typename T> T *field(int size)
{
    T *data=nullptr;
    checked(cudaMallocManaged(&data,size*sizeof(T)));
    return data;
}
void syncDevice(){checked(cudaDeviceSynchronize());}
#else
template<typename F> void parallel(int n,F fn)
{
    int count=std::clamp(int(std::thread::hardware_concurrency())-2,1,16);
    std::vector<std::thread> threads;
    for(int k=0;k<count;k++)
        threads.emplace_back([&,k](){
            for(int j=k*n/count;j<(k+1)*n/count;j++)fn(j);
        });
    for(auto &thread:threads)thread.join();
}
template<typename T> T *field(int size){return new T[size];}
void syncDevice(){}
#endif

int main(int argc,char **argv)
{
    if(argc!=4)return 1;
    int step=std::atoi(argv[3]);
    if(step!=2&&step!=16)return 1;
    Grid g{step==2?2561:1025,step};
    const int n=g.area();
    auto tick=std::chrono::steady_clock::now();
    float *original=field<float>(n);
    FILE *input=std::fopen(argv[1],"rb");
    if(!input||std::fread(original,sizeof(float),n,input)!=size_t(n)||std::fgetc(input)!=EOF)return 2;
    std::fclose(input);
    Rock *rock=field<Rock>(n);
    Light *lighting=field<Light>(n);
    float *z=field<float>(n),*tmp=field<float>(n),*inv=field<float>(n);
    float *rain=field<float>(n),*runoff=field<float>(n);
    RUN(beds,original,z,rock);
    for(int pass=0;pass<2;++pass)
    {
        RUN(slope,z,inv,rain);
        for(int j=0;j<84;j++)
        {
            RUN(watershed,z,inv,rain,tmp);
            std::swap(tmp,rain);
        }
        RUN(erode,rain,rock,z,runoff);
        for(int j=0;j<13;++j)
        {
            RUN(slip,z,original,rock,tmp);
            std::swap(z,tmp);
        }
    }
    for(int j=0;j<6;j++)
    {
        RUN(despeckle,z,rock,tmp);
        std::swap(z,tmp);
    }
    RUN(bake,z,runoff,lighting);
    syncDevice();
    FILE *output=std::fopen(argv[2],"wb");
    if(!output||std::fwrite(original,sizeof(float),n,output)!=size_t(n)||
       std::fwrite(lighting,sizeof(Light),n,output)!=size_t(n)||std::fclose(output))return 4;
    auto end=std::chrono::steady_clock::now();
    std::printf("Wrote %dx%d relief, sky, sunlight and drainage in %.3f seconds.\n",g.width,g.width,
                std::chrono::duration<double>(end-tick).count());
}
