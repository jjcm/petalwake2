#pragma once
#include "Voxel.cuh"

namespace Cloud
{
// All distances are in km within a ring. The inner and outer rings have
// distinct tower placements. They are rendered from the same sun vector.
// The outer ring is 2.32 times farther away and wider in world space.
struct Ring
{
    int size,slices,near;
    V origin,span,inv;
    float ceiling;
    BOTH V world(V uv) const {return origin+span*uv;}
    BOTH V tex(V p) const {return (p-origin)*inv;}
};

struct Cell
{
    V center;
    float radius;
    V inverse;
    float base;
};
constexpr int Bins=64;
constexpr float Extent=8.87f;
struct Slab
{
    int first,count;
    float bottom,top;
};
struct System
{
    const Slab *bins;
    const Cell *cells;
};
struct Group
{
    float degrees,range,halfWidth,base,height;
};

struct Banks
{
    std::vector<Cell> source,sorted;
    std::vector<Slab> bins;
    std::mt19937 random;
    float between(float low,float high)
    {
        return mix(low,high,float(random()>>8)/16777216.f);
    }
    void lobe(V o,V r,float bottom)
    {
        V inv{1.f/r.x,1.f/r.y,1.f/r.z};
        source.push_back({o,std::min({r.x,r.y,r.z}),inv,bottom});
    }
    void head(V center,float radius,float bottom,int level)
    {
        lobe(center,vec(between(.85f,1.13f),between(.88f,1.16f),between(.87f,1.13f))*radius,bottom);
        if(!level || radius<.077f)return;
        int children=level==2?9:4;
        float spin=between(-pi,pi);
        for(int i=0;i<children;++i)
        {
            float a=spin+2.399963f*i+between(-.44f,.44f);
            float t=between(-.612f,1.43f);
            V offset=axis(a)*cosf(t)+vec(0,0,sinf(t));
            V o=center+offset*(radius*between(.639f,1.103f));
            float r=radius*between(.297f,.65f);
            if(o.z+r<bottom+.038f||o.z+r>5.76f)continue;
            head(o,r,bottom,level-1);
        }
    }
    void cluster(Group g)
    {
        V radial=axis(g.degrees*pi/180.f);
        V across=vec(-radial.y,radial.x,0);
        const V up=vec(0,0,1);
        V o=radial*g.range+up*g.base;
        float peak=between(-.56f,.48f);
        int count=8+int(3.f*g.halfWidth);
        for(int j=0;j<count;++j)
        {
            float a=(j/float(count-1)-.5f)*1.85f;
            float hump=ramp(1.264f,.043f,fabsf(a-peak));
            float spread=g.halfWidth*(1.-.51f*fabsf(a));
            float depth=between(-.318f,.366f)*spread;
            V p=o+across*(g.halfWidth*(a+between(-.037f,.037f)))+radial*depth;
            float floor=g.base+between(-.047f,.062f);
            float cap=g.height*(.287f+.713f*hump)*between(.38f,1.041f);
            float r=std::min(cap*.46f,spread*between(.21f,.4f));
            float trunk=std::max(.0f,cap-r);
            float w=std::min(.58f,spread*between(.262f,.506f));
            lobe(p+up*(.144f*cap),vec(w,w,.247f*cap),floor);
            if(trunk>r*.97f)
                lobe(p+up*(.481f*trunk),vec(r*1.236f,r*1.218f,.614f*trunk),floor);
            V top=p+up*trunk+vec(.126f,.063f,0)*trunk;
            head(top,r,floor,r>.15f?2:1);
        }
        // One stronger current curls away from the flat condensation base.
        if(g.height>1.03f)
        {
            float r=std::min(.863f,g.height*.279f);
            V root=o+across*(peak*g.halfWidth)-radial*(.171f*g.halfWidth);
            for(int i=0;i<3;++i)
            {
                float f=(i+.6f)/3.6f;
                V p=root+vec(.138f,.087f,1)*(g.height*f);
                head(p,r*between(.82f,1.18f),g.base,2);
            }
        }
    }
    void local(int shape)
    {
        // Each fly-through mass occupies a 4 x 1.56 x 2 km region during
        // the bake. Keep a few eroded gaps between the smaller updrafts.
        const float peak[]  ={ .26f,-.59f, .76f,-.12f, .46f,-.71f,.18f, .91f};
        const float height[]={1.07f,1.37f, .66f,1.13f, .93f, .41f,.84f,1.42f};
        const float extent[]={1.36f,1.54f,1.24f,1.14f,1.62f,1.48f,1.68f,1.53f};
        const V up{0,0,1};
        for(int k=0;k<15;k++)
        {
            float fraction=(k-7)/7.f;
            float x=fraction*extent[shape]+between(-.093f,.093f);
            float bank=ramp(1.41f,0.f,fabsf(x-peak[shape]));
            if(k!=8 && between(0.f,1.f)>.65f+.33f*bank)continue;
            float w=1.f-.32f*fabsf(fraction);
            float radius=between(.194f,.389f)*w;
            float floor=.023f+between(-.03f,.031f);
            V root=vec(x,between(-.218f,.176f),floor);
            float elevation=height[shape]*mix(.331f,1.f,bank)*between(.55f,1.1f);
            float r=std::min(elevation*.596f,radius);
            V summit=root+vec(.071f,-.12f,1.f)*(elevation-r*.812f);
            head(summit,r,floor,2);
            lobe(root+up*elevation*.203f,vec(radius*1.13f,radius*1.17f,elevation*.343f),floor);
            if(elevation>.736f)
                head(root+up*elevation*.419f,radius*1.154f,floor,1);
        }
        V center=vec(peak[shape],0.f,0.f);
        float h=height[shape];
        for(int k=0;k<3;k++)
        {
            V p=center+vec(.131f,.056f,1.f)*(h*(k+.54f)/3.32f);
            head(p,fminf(h*.342f,.42f),0.f,2);
        }
    }
    explicit Banks(bool front,int shape=-1):random(shape>=0?63027u+32833u*shape:front?385271u:768082u)
    {
        if(shape>=0)local(shape);
        else
        {
        // Leave a broken window around the sun over the sea. Vary bases
        // and sizes across the mountains and the warm coastal stretch.
        const Group foreground[]={
            {  9,6.29f,2.06f,1.79f,1.67f},
            { 38,5.13f, .93f,2.21f, .51f},
            { 64,6.43f,1.28f,1.88f, .924f},
            {100,6.16f,2.46f,1.86f,2.29f},
            {134,6.47f,1.62f,1.79f,1.18f},
            {158,5.94f, .76f,2.13f, .41f},
            {186,6.81f,2.43f,1.95f,1.54f},
            {229,6.43f,1.62f,1.79f,1.79f},
            {259,5.87f,1.34f,1.87f,1.12f},
            {280,6.87f,1.65f,1.85f,1.97f},
            {327,6.23f,1.743f,1.68f,1.59f},
            {347,5.72f, .83f,2.07f,.613f}};
        if(front)for(auto g:foreground)cluster(g);
        else for(int j=0;j<25;++j)
        {
            cluster({14.4f*j+between(-4.f,5.f),between(5.97f,7.03f),between(.77f,1.79f),
                     between(.574f,.772f),between(.411f,1.585f)});
        }
        const int shreds=front?26:42;
        for(int j=0;j<shreds;++j)
        {
            float a=between(-pi,pi);
            float bottom=front?between(1.42f,2.73f):between(.426f,1.26f);
            V o=axis(a)*between(4.91f,7.571f)+vec(0,0,bottom);
            float r=between(.087f,.286f);
            for(int k=0;k<6;k++)
            {
                V p=o+axis(a+pi*.5f)*between(-.49f,.49f)+vec(0,0,between(0,.68f)*r);
                lobe(p,vec(1.41f,1.34f,between(.421f,.843f))*r,bottom);
            }
        }

        }
        // A block of nearby voxels reads a short contiguous lobe list.
        // The margin includes the largest turbulence displacement.
        constexpr float tile=2.f*Extent/Bins;
        for(int y=0;y<Bins;y++)for(int x=0;x<Bins;x++)
        {
            const float midx=(x+.5f)*tile-Extent;
            const float midy=(y+.5f)*tile-Extent;
            Slab slab{int(sorted.size()),0,100.f,-100.f};
            for(auto c:source)
            {
                float margin=tile*.5f+.638f;
                if(fabsf(midx-c.center.x)>1.243f/c.inverse.x+margin ||
                   fabsf(midy-c.center.y)>1.243f/c.inverse.y+margin)continue;
                sorted.push_back(c);
                slab.bottom=std::min(slab.bottom,c.base-.241f);
                slab.top=std::max(slab.top,c.center.z+1.09f/c.inverse.z+.438f);
            }
            slab.count=int(sorted.size())-slab.first;
            bins.push_back(slab);
        }
        std::printf("Placed %zu lobes, %.1f per cell\n",source.size(),float(sorted.size())/bins.size());
    }
};

DEVICE float mass(V world,System cells,cudaTextureObject_t turbulent,int layer)
{
    int i=int((world.x+Extent)*(Bins/(2.f*Extent)));
    int j=int((world.y+Extent)*(Bins/(2.f*Extent)));
    const Slab& range=cells.bins[min(i,Bins-1)+Bins*min(j,Bins-1)];
    if(world.z<range.bottom || world.z>range.top || range.count==0)return 0.f;
    V pos=layer?world:world+vec(3.97f,11.74f,4.25f);
    if(layer>1)pos=world*1.628f+vec(2.861f,1.331f,3.636f)*float(layer);
    float4 low=texture(turbulent,pos*.1017f);
    float4 a=texture(turbulent,pos*.214f+rgb(low)*.061f);
    float4 b=texture(turbulent,pos*.473f+rgb(a)*.042f);
    V w=(rgb(low)-vec(.5f))*.537f+(rgb(a)-vec(.5f))*.278f+(rgb(b)-vec(.5f))*.129f;
    float scale=layer>1?.61f:1.f;
    V p=world+w*vec(1.f,1.f,.752f)*scale;
    float field=-8.f,base=0.f;
    const Cell* start=cells.cells+range.first;
    for(int n=0;n<range.count;n++)
    {
        Cell c=start[n];
        V rel=(p-c.center)*c.inverse;
        float distance=(1.f-sqrtf(dot(rel,rel)))*c.radius;
        if(distance>field)
        {
            field=distance;
            base=c.base;
        }
    }
    if(field<-.237f)return 0.f;
    float4 c=texture(turbulent,pos*1.18f+rgb(b)*.075f);
    float4 d=texture(turbulent,pos*2.63f+rgb(c)*.031f);
    float4 e=texture(turbulent,pos*6.371f+rgb(d)*.063f);
    float relief=.386f*(a.w-.521f)+.249f*(b.w-.511f)+.133f*(c.w-.531f)+.077f*(d.w-.549f)+.042f*(e.w-.537f);
    float height=world.z-base+.145f*(a.y-.532f)+.097f*(b.x-.48f)+.063f*(c.z-.52f)+.034f*(d.w-.54f);
    float foot=ramp(-.052f,.109f,height);
    float canopy=ramp(-.047f,.131f,field/scale+relief+.016f);
    if(layer>1)
    {
        float fray=.086f*(a.w-.53f)+.049f*(c.w-.49f);
        float bodyFade=ramp(1.94f,1.568f,fabsf(world.x)+fray);
        bodyFade*=ramp(.718f,.446f,fabsf(world.y)+fray);
        bodyFade*=ramp(1.72f,1.416f,world.z+fray);
        foot*=bodyFade;
    }
    float body=.36f+.46f*low.z+.21f*a.z+.14f*c.x;
    return sat(foot*canopy*body*ramp(8.843f,8.53f,fmaxf(fabsf(world.x),fabsf(world.y))));
}
}
