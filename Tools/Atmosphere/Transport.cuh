#pragma once
#include "Banks.cuh"

namespace Cloud
{
constexpr float Extinction=16.73f;

__global__ void form(Ring band,System cells,cudaTextureObject_t turbulent,cudaSurfaceObject_t target)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    int z=blockIdx.z*blockDim.z+threadIdx.z;
    if(x>=band.size||y>=band.size||z>=band.slices)return;
    V uv=cell(x,y,z,band.size,band.slices);
    float rho=mass(band.world(uv),cells,turbulent,band.near);
    surf3Dwrite(byte(rho),target,x,y,z);
}

// Integrate optical depth along a beam. The shortest steps resolve the
// silver edge of the cloud, the longer ones cover other cells in the group.
template<int Samples> DEVICE float optical(cudaTextureObject_t field,V p,V dir,float step,float ratio)
{
    float integral=0.f;
    #pragma unroll 4
    for(int i=0;i<Samples;++i)
    {
        V q=p+dir*(step*.5f);
        integral+=tex3D<float>(field,q.x,q.y,q.z)*step;
        p=p+dir*step;
        step*=ratio;
    }
    return Extinction*integral;
}

DEVICE float diffuse(float tau)
{
    // Broad ambient irradiance persists farther into a cloud than a
    // directional beam. Successive scattering orders soften the penumbra.
    return .41f*expf(-.67f*tau)+.36f*expf(-.158f*tau)+.23f*expf(-.042f*tau);
}

__global__ void illuminate(Ring band,cudaTextureObject_t field,cudaSurfaceObject_t target)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    int z=blockIdx.z*blockDim.z+threadIdx.z;
    if(x>=band.size||y>=band.size||z>=band.slices)return;
    V p=cell(x,y,z,band.size,band.slices);
    const float rho=tex3D<float>(field,p.x,p.y,p.z);
    uchar4 result{0,0,0,0};
    if(rho>.001f)
    {
        const V sun=band.near>1?vec(-.884f,-.231f,.407f):vec(.545f,-.733f,.407f);
        float tau=optical<34>(field,p,sun*band.inv,.008f,1.162f);
        float hard=expf(-tau);
        float order2=expf(-.354f*tau);
        float order3=expf(-.093f*tau);
        float beam=.563f*hard+.28f*order2+.157f*order3;
        float top=diffuse(optical<18>(field,p,vec(0,0,1)*band.inv,.019f,1.248f));
        float wide=0,side=0;
        for(int k=0;k<7;++k)
        {
            float a=k*2.399963f;
            V dir=axis(a);
            dir.z=k<4?.801f:.176f;
            dir=dir*(1.f/length(dir));
            float occ=optical<14>(field,p,dir*band.inv,.023f,1.367f);
            wide+=diffuse(occ);
            side+=expf(-.673f*occ);
        }
        float environment=.282f*top+.572f*wide/7.f+.146f*side/7.f;
        float scatter=.331f*order3*environment+.669f*environment;
        float silver=(.71f*hard+.211f*order2+.079f*order3)*(.617f+.383f*side/7.f);
        result=pack(beam*rho,scatter*rho,silver*rho,rho);
    }
    surf3Dwrite(result,target,x*sizeof(uchar4),y,z);
}

DEVICE float4 integrate(cudaTextureObject_t lighting,Ring band,V dir,float jitter)
{
    // A cylindrical annulus bounds the occupied region. Skip its empty
    // centre even when the ray grazes the underside of the cloud bank.
    float inverse=rsqrtf(fmaxf(1.e-5f,dir.x*dir.x+dir.y*dir.y));
    float rise=fmaxf(1.e-5f,dir.z);
    float first=fmaxf(2.47f*inverse,band.origin.z/rise);
    float stop=fminf(10.47f*inverse,(band.origin.z+band.span.z)/rise);
    if(dir.z<=.001f||first>=stop)return {0,0,0,0};
    const float dt=fmaxf(.0047f,band.span.x/band.size*.79f);
    const V origin=band.tex(vec(0));
    const V delta=dir*band.inv;
    float trans=1.f;
    V light=vec(0);
    for(float t=first+jitter*dt;t<stop && trans>.00146f;t+=dt)
    {
        float4 v=texture(lighting,origin+delta*t);
        if(v.w<=.001f)continue;
        float a=1.f-expf(-v.w*Extinction*dt);
        light=light+rgb(v)*(trans*a/v.w);
        trans*=1-a;
    }
    return make_float4(light.x,light.y,light.z,1.f-trans);
}

__global__ void panorama(Ring band,cudaTextureObject_t field,int w,int h,int samples,uchar4 *image)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    if(x>=w||y>=h)return;
    unsigned int key=x+y*w;
    V sum=vec(0);
    float coverage=0.f;
    for(int j=0;j<samples;++j)
    {
        float a=((x+(j+.5f)/samples)/w-.5f)*2.f*pi;
        float b=(y+fmodf(j*.618034f+.5f,1.f))/h;
        float altitude=mix(band.ceiling,-.037f,b);
        V dir=vec(cosf(a)*cosf(altitude),sinf(a)*cosf(altitude),sinf(altitude));
        float4 ray=integrate(field,band,dir,.5f+.49f*signedNoise(key+j*81721u));
        sum=sum+rgb(ray);
        coverage+=ray.w;
    }
    sum=sum*(1.f/fmaxf(.001f,coverage));
    image[key]=pack(sum.x,sum.y,sum.z,coverage/samples);
}
}
