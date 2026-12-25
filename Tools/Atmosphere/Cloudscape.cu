// Offline CUDA bake. The game only uses the resulting 2D texture.
// nvcc -std=c++17 -O3 -arch=native Cloudscape.cu -o cloudscape
// ./cloudscape cloudscape.raw 8192 2048 6
#include "Transport.cuh"

namespace Cloud
{
inline unsigned groups(int n,int size){return unsigned((n+size-1)/size);}

void render(bool front,int samples,int width,int size,cudaTextureObject_t turbulent,FILE *out)
{
    Banks banks(front);
    Buffer<Cell> cells(banks.sorted.size());
    Buffer<Slab> bins(banks.bins.size());
    cells.send(banks.sorted.data());
    bins.send(banks.bins.data());
    float bottom=front?.813f:.136f;
    float height=front?5.61f:3.628f;
    int slices=int(ceilf(size*height/(2.f*Extent)));
    int rows=width/4;
    Ring band{size,slices,int(front),vec(-Extent,-Extent,bottom),vec(2.f*Extent,2.f*Extent,height),
              vec(.5f/Extent,.5f/Extent,1.f/height),front?1.11f:.641f};
    std::printf("%s annulus. %d x %d x %d voxels\n",front?"Inner":"Outer",size,size,slices);
    Field<unsigned char> density(size,size,slices);
    Field<uchar4> lighting(size,size,slices);
    dim3 threads(8,8,4),blocks(groups(size,8),groups(size,8),groups(slices,4));
    mark("Allocated fields");
    form<<<blocks,threads>>>(band,System{bins.device,cells.device},turbulent,density.write);
    mark("Condensation");
    illuminate<<<blocks,threads>>>(band,density.read,lighting.write);
    mark("Transport");
    std::vector<uchar4> pixels(size_t(rows)*width);
    Buffer<uchar4> image(pixels.size());
    panorama<<<dim3(groups(width,16),groups(rows,8)),dim3(16,8)>>>(band,lighting.read,width,rows,samples,image.device);
    image.receive(pixels.data());
    mark("Projection");
    double coverage=0;
    for(auto px:pixels)coverage+=px.w;
    std::printf("Projected coverage %.2f%%\n",100.*coverage/(pixels.size()*255.));
    if(std::fwrite(pixels.data(),sizeof(uchar4),pixels.size(),out)!=pixels.size())
    {
        std::perror("Output file");
        std::exit(1);
    }
}
}

int main(int argc,char **argv)
{
    using namespace Cloud;
    if(argc!=5)
    {
        std::fprintf(stderr,"Usage: cloudscape output.raw atlas-width field-width samples\n");
        return 1;
    }
    int width=std::atoi(argv[2]);
    int size=std::atoi(argv[3]);
    int samples=std::atoi(argv[4]);
    if(width<512||width>16384||width%4||size<128||size>2048||samples<1||samples>64)return 1;
    cudaDeviceProp device;
    CUDA(cudaGetDeviceProperties(&device,0));
    size_t free=0,total=0;
    CUDA(cudaMemGetInfo(&free,&total));
    size_t estimated=uint64_t(size)*size*(1+size*6/17)*5+size_t(width)*width+(1ull<<29);
    std::printf("%s with %.1f GiB available. Solver needs at most %.1f GiB.\n",
                device.name,double(free)/(1ull<<30),double(estimated)/(1ull<<30));
    if(free<estimated)return 2;
    FILE* fp=std::fopen(argv[1],"wb");
    if(!fp){std::perror("Output file");return 1;}
    mark("Startup");
    constexpr int n=256;
    Field<uchar4> flow(n,n,n,true);
    turbulence<<<dim3(n/8,n/8,n/4),dim3(8,8,4)>>>(flow.write,n);
    mark("Turbulence");
    render(false,samples,width,size,flow.read,fp);
    render(true,samples,width,size,flow.read,fp);
    return std::fclose(fp);
}
