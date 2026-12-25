// Pack eight clouds for runtime ray marching and a tileable turbulence
// volume. Keep the coarser wind and density queries in the same coordinates.
#include "Transport.cuh"

namespace Cloud
{
// Resolve the simulated fields to the same box sampled by the shader.
// Weight light by extinction before averaging. A transparent neighbour
// should not dim the edge that is still occupied.
__global__ void resolve(cudaTextureObject_t light,uchar4 *result)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    int z=blockIdx.z*blockDim.z+threadIdx.z;
    if(x>=256 || y>=128 || z>=128)return;
    V uv=vec((x+.5f)/256.f,(y+.5f)/128.f,(z+.5f)/128.f);
    V flux=vec(0.f);
    float water=0.f;
    for(int depth=-1;depth<=1;depth+=2)for(int row=-3;row<=3;row+=2)for(int col=-1;col<=1;col+=2)
    {
        V offset=vec(col/1024.f,row/1024.f,depth/512.f);
        float4 sample=texture(light,uv+offset);
        flux=flux+rgb(sample);
        water+=sample.w;
    }
    flux=flux*(1.f/fmaxf(water,.0001f));
    result[(z*128+y)*256+x]=pack(flux.x,flux.y,flux.z,water/16.f);
}
__global__ void resolveTurbulence(cudaTextureObject_t field,uchar4* result)
{
    int x=blockIdx.x*blockDim.x+threadIdx.x;
    int y=blockIdx.y*blockDim.y+threadIdx.y;
    int z=blockIdx.z*blockDim.z+threadIdx.z;
    V uv=cell(x,y,z,128,128);
    float4 t=texture(field,uv);
    result[(z*128+y)*128+x]=pack(t.x,t.y,t.z,t.w);
}
void write(FILE *fp,const Buffer<uchar4> &image,std::vector<uchar4>& pixels)
{
    image.receive(pixels.data());
    if(std::fwrite(pixels.data(),sizeof(uchar4),pixels.size(),fp)!=pixels.size())
    {
        std::perror("Output file");
        std::exit(1);
    }
}
void local(int shape,cudaTextureObject_t flow,FILE *fp)
{
    Banks system(true,shape);
    Buffer<Cell> cells(system.sorted.size());
    Buffer<Slab> bins(system.bins.size());
    cells.send(system.sorted.data());
    bins.send(system.bins.data());
    constexpr int size=512,depth=256;
    Ring band{size,depth,shape+2,vec(-2.f,-.78f,-.19f),vec(4.f,1.56f,2.f),
              vec(.25f,1.f/1.56f,.5f),0.f};
    Field<unsigned char> density(size,size,depth);
    Field<uchar4> light(size,size,depth);
    dim3 threads(8,8,4),blocks(size/8,size/8,depth/4);
    form<<<blocks,threads>>>(band,System{bins.device,cells.device},flow,density.write);
    illuminate<<<blocks,threads>>>(band,density.read,light.write);
    std::vector<uchar4> pixels(256*128*128);
    Buffer<uchar4> image(pixels.size());
    resolve<<<dim3(256/8,128/8,128/4),threads>>>(light.read,image.device);
    write(fp,image,pixels);
    mark("Cloud resolved");
}
}
int main(int argc,char **argv)
{
    using namespace Cloud;
    if(argc!=2)return 1;
    FILE* fp=std::fopen(argv[1],"wb");
    if(!fp){std::perror("Output file");return 1;}
    constexpr int n=256;
    mark("Startup");
    Field<uchar4> flow(n,n,n,true);
    turbulence<<<dim3(n/8,n/8,n/4),dim3(8,8,4)>>>(flow.write,n);
    for(int i=0;i<8;i++)local(i,flow.read,fp);
    std::vector<uchar4> pixels(128*128*128);
    Buffer<uchar4> image(pixels.size());
    resolveTurbulence<<<dim3(16,16,32),dim3(8,8,4)>>>(flow.read,image.device);
    write(fp,image,pixels);
    return std::fclose(fp);
}
