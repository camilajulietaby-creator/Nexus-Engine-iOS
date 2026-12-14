// E05: executes the compiled SPIR-V post-processing fragment shaders (tonemap, bloom downsample, FXAA) on whatever Vulkan device is present (llvmpipe in CI)
// over a known input image and compares to a CPU reference. Standalone: raw Vulkan, no dependency on the engine RHI backend.
// usage: shader_exec_test <dir with fn.spv files>     exit 0 = pass, 77 = no Vulkan device (ctest SKIP), 1 = fail
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <fstream>
#define VK(x) do{ VkResult r_=(x); if(r_!=VK_SUCCESS){ std::printf("Vulkan error %d at %s:%d (%s)\n",(int)r_,__FILE__,__LINE__,#x); std::exit(1);} }while(0)
namespace {
constexpr uint32_t W=32,H=32;
struct V4{ float v[4]; };
VkInstance inst; VkPhysicalDevice pd; VkDevice dev; VkQueue q; uint32_t qfam; VkCommandPool pool; VkPhysicalDeviceMemoryProperties memp;
uint32_t memType(uint32_t bits,VkMemoryPropertyFlags want){ for(uint32_t i=0;i<memp.memoryTypeCount;i++) if((bits&(1u<<i))&&(memp.memoryTypes[i].propertyFlags&want)==want) return i; std::printf("no memory type\n"); std::exit(1); }
struct Buf{ VkBuffer b; VkDeviceMemory m; void* p; };
Buf mkBuf(size_t size,VkBufferUsageFlags u){ Buf r; VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size=size; bi.usage=u; VK(vkCreateBuffer(dev,&bi,nullptr,&r.b));
  VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev,r.b,&mr); VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize=mr.size;
  ai.memoryTypeIndex=memType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT); VK(vkAllocateMemory(dev,&ai,nullptr,&r.m)); VK(vkBindBufferMemory(dev,r.b,r.m,0)); VK(vkMapMemory(dev,r.m,0,size,0,&r.p)); return r; }
struct Img{ VkImage i; VkDeviceMemory m; VkImageView v; };
Img mkImg(VkImageUsageFlags u){ Img r; VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ii.imageType=VK_IMAGE_TYPE_2D; ii.format=VK_FORMAT_R32G32B32A32_SFLOAT; ii.extent={W,H,1}; ii.mipLevels=1; ii.arrayLayers=1;
  ii.samples=VK_SAMPLE_COUNT_1_BIT; ii.tiling=VK_IMAGE_TILING_OPTIMAL; ii.usage=u; ii.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; VK(vkCreateImage(dev,&ii,nullptr,&r.i));
  VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev,r.i,&mr); VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize=mr.size; ai.memoryTypeIndex=memType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VK(vkAllocateMemory(dev,&ai,nullptr,&r.m)); VK(vkBindImageMemory(dev,r.i,r.m,0));
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image=r.i; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=ii.format; vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}; VK(vkCreateImageView(dev,&vi,nullptr,&r.v)); return r; }
void barrier(VkCommandBuffer c,VkImage i,VkImageLayout a,VkImageLayout b,VkAccessFlags sa,VkAccessFlags da,VkPipelineStageFlags ss,VkPipelineStageFlags ds){
  VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; m.oldLayout=a; m.newLayout=b; m.srcAccessMask=sa; m.dstAccessMask=da; m.srcQueueFamilyIndex=m.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED; m.image=i; m.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(c,ss,ds,0,0,nullptr,0,nullptr,1,&m); }
std::vector<uint32_t> loadSpv(const std::string& p){ std::ifstream f(p,std::ios::binary|std::ios::ate); if(!f){ std::printf("cannot open %s\n",p.c_str()); std::exit(1);} size_t n=(size_t)f.tellg(); std::vector<uint32_t> d(n/4); f.seekg(0); f.read((char*)d.data(),n); return d; }

// ---- GPU run: fragment shader `fn` over the fullscreen triangle; input image (RGBA32F), UBO bytes at set 1 binding 0; returns W*H RGBA floats
VkDescriptorSetLayout dsl[4]; VkPipelineLayout play; VkRenderPass rp; VkSampler sampNearest,sampLinear; std::string spvDir; VkShaderModule vsMod;
VkShaderModule mod(const std::string& fn){ auto c=loadSpv(spvDir+"/"+fn+".spv"); VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; si.codeSize=c.size()*4; si.pCode=c.data(); VkShaderModule m; VK(vkCreateShaderModule(dev,&si,nullptr,&m)); return m; }
std::vector<V4> runFragment(const std::string& fn,const void* ubo,size_t uboSize,const std::vector<V4>& in0,const std::vector<V4>& in1,bool linear){
  Img src0=mkImg(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT), src1=mkImg(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT), dst=mkImg(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Buf st0=mkBuf(W*H*16,VK_BUFFER_USAGE_TRANSFER_SRC_BIT), st1=mkBuf(W*H*16,VK_BUFFER_USAGE_TRANSFER_SRC_BIT), rb=mkBuf(W*H*16,VK_BUFFER_USAGE_TRANSFER_DST_BIT), ub=mkBuf(256,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
  std::memcpy(st0.p,in0.data(),W*H*16); std::memcpy(st1.p,in1.data(),W*H*16); std::memset(ub.p,0,256); std::memcpy(ub.p,ubo,uboSize);
  VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO}; fi.renderPass=rp; fi.attachmentCount=1; fi.pAttachments=&dst.v; fi.width=W; fi.height=H; fi.layers=1; VkFramebuffer fb; VK(vkCreateFramebuffer(dev,&fi,nullptr,&fb));
  VkShaderModule fs=mod(fn);
  VkPipelineShaderStageCreateInfo ss[2]{{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
  ss[0].stage=VK_SHADER_STAGE_VERTEX_BIT; ss[0].module=vsMod; ss[0].pName="main"; ss[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; ss[1].module=fs; ss[1].pName="main";
  VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount=1; vp.scissorCount=1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=VK_CULL_MODE_NONE; rs.lineWidth=1.f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState cba{}; cba.colorWriteMask=0xF; VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount=1; cb.pAttachments=&cba;
  VkDynamicState dyn[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; ds.dynamicStateCount=2; ds.pDynamicStates=dyn;
  VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; gi.stageCount=2; gi.pStages=ss; gi.pVertexInputState=&vin; gi.pInputAssemblyState=&ia; gi.pViewportState=&vp; gi.pRasterizationState=&rs; gi.pMultisampleState=&ms;
  gi.pColorBlendState=&cb; gi.pDynamicState=&ds; gi.layout=play; gi.renderPass=rp; VkPipeline pipe; VK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&gi,nullptr,&pipe));
  VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,2},{VK_DESCRIPTOR_TYPE_SAMPLER,1}}; VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dpi.maxSets=3; dpi.poolSizeCount=3; dpi.pPoolSizes=ps; VkDescriptorPool dp; VK(vkCreateDescriptorPool(dev,&dpi,nullptr,&dp));
  VkDescriptorSetLayout ls[3]={dsl[1],dsl[2],dsl[3]}; VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; dai.descriptorPool=dp; dai.descriptorSetCount=3; dai.pSetLayouts=ls; VkDescriptorSet sets[3]; VK(vkAllocateDescriptorSets(dev,&dai,sets));
  VkDescriptorBufferInfo dbi{ub.b,0,256}; VkDescriptorImageInfo ii[2]={{VK_NULL_HANDLE,src0.v,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{VK_NULL_HANDLE,src1.v,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}}; VkDescriptorImageInfo si{linear?sampLinear:sampNearest,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_UNDEFINED};
  VkWriteDescriptorSet w[4]{}; for(auto& x:w) x.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  w[0].dstSet=sets[0]; w[0].dstBinding=0; w[0].descriptorCount=1; w[0].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[0].pBufferInfo=&dbi;
  w[1].dstSet=sets[1]; w[1].dstBinding=0; w[1].descriptorCount=1; w[1].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; w[1].pImageInfo=&ii[0];
  w[2].dstSet=sets[1]; w[2].dstBinding=1; w[2].descriptorCount=1; w[2].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; w[2].pImageInfo=&ii[1];
  w[3].dstSet=sets[2]; w[3].dstBinding=0; w[3].descriptorCount=1; w[3].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLER; w[3].pImageInfo=&si; vkUpdateDescriptorSets(dev,4,w,0,nullptr);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; cai.commandPool=pool; cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount=1; VkCommandBuffer c; VK(vkAllocateCommandBuffers(dev,&cai,&c));
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c,&bi));
  VkImage imgs[2]={src0.i,src1.i}; VkBuffer sb[2]={st0.b,st1.b};
  for(int k=0;k<2;k++){ barrier(c,imgs[k],VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy bc{}; bc.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1}; bc.imageExtent={W,H,1}; vkCmdCopyBufferToImage(c,sb[k],imgs[k],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&bc);
    barrier(c,imgs[k],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT); }
  VkRenderPassBeginInfo rb2{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; rb2.renderPass=rp; rb2.framebuffer=fb; rb2.renderArea={{0,0},{W,H}}; vkCmdBeginRenderPass(c,&rb2,VK_SUBPASS_CONTENTS_INLINE);
  vkCmdBindPipeline(c,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
  VkViewport v{0.f,(float)H,(float)W,-(float)H,0.f,1.f}; vkCmdSetViewport(c,0,1,&v);   // negative height: clip y=+1 is the top row, as in Metal (README.md)
  VkRect2D sc{{0,0},{W,H}}; vkCmdSetScissor(c,0,1,&sc); vkCmdBindDescriptorSets(c,VK_PIPELINE_BIND_POINT_GRAPHICS,play,1,3,sets,0,nullptr); vkCmdDraw(c,3,1,0,0); vkCmdEndRenderPass(c);
  VkBufferImageCopy bc{}; bc.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1}; bc.imageExtent={W,H,1}; vkCmdCopyImageToBuffer(c,dst.i,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rb.b,1,&bc);
  VK(vkEndCommandBuffer(c)); VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO}; sub.commandBufferCount=1; sub.pCommandBuffers=&c; VK(vkQueueSubmit(q,1,&sub,VK_NULL_HANDLE)); VK(vkQueueWaitIdle(q));
  std::vector<V4> out(W*H); std::memcpy(out.data(),rb.p,W*H*16); return out; }

// ---- CPU references
float sat(float x){ return std::min(1.f,std::max(0.f,x)); }
float lum(const float* c){ return c[0]*0.2126f+c[1]*0.7152f+c[2]*0.0722f; }
float toSRGB(float c){ return c<=0.0031308f? c*12.92f : 1.055f*std::pow(std::max(c,0.f),1.f/2.4f)-0.055f; }
float fromSRGB(float c){ return c<=0.04045f? c/12.92f : std::pow((c+0.055f)/1.055f,2.4f); }
V4 texN(const std::vector<V4>& t,float u,float v){ int x=(int)std::floor(u*W),y=(int)std::floor(v*H); x=std::min((int)W-1,std::max(0,x)); y=std::min((int)H-1,std::max(0,y)); return t[y*W+x]; }
V4 texL(const std::vector<V4>& t,float u,float v){ float fx=u*W-0.5f,fy=v*H-0.5f; int x0=(int)std::floor(fx),y0=(int)std::floor(fy); float ax=fx-x0,ay=fy-y0; V4 r;
  auto px=[&](int x,int y){ x=std::min((int)W-1,std::max(0,x)); y=std::min((int)H-1,std::max(0,y)); return t[y*W+x]; };
  for(int k=0;k<4;k++){ float a=px(x0,y0).v[k]*(1-ax)+px(x0+1,y0).v[k]*ax, b=px(x0,y0+1).v[k]*(1-ax)+px(x0+1,y0+1).v[k]*ax; r.v[k]=a*(1-ay)+b*ay; } return r; }
struct ToneP{ float exposure,brightness,contrast,saturation,gamma,vignette,bloomIntensity; uint32_t toneMapper; float wb[4],cf[4],texel[4]; uint32_t outputLinear,writeLuma,pad[2]; };
static_assert(sizeof(ToneP)==96,"std140 layout of ToneMapParams");
V4 refTonemap(const ToneP& p,float u,float v,V4 h,V4 b){
  float c[3]; for(int i=0;i<3;i++){ c[i]=h.v[i]+b.v[i]*p.bloomIntensity; c[i]=std::max(c[i]*p.exposure,0.f)*p.wb[i]*p.cf[i]; }
  if(p.toneMapper==0) for(int i=0;i<3;i++){ float x=c[i]; c[i]=sat((x*(2.51f*x+0.03f))/(x*(2.43f*x+0.59f)+0.14f)); }
  else if(p.toneMapper==1){ float l=lum(c); for(int i=0;i<3;i++) c[i]/=1.f+l; } else for(int i=0;i<3;i++) c[i]=sat(c[i]);
  for(int i=0;i<3;i++) c[i]*=p.brightness;
  float e[3]; for(int i=0;i<3;i++) e[i]=toSRGB(sat(c[i]));
  for(int i=0;i<3;i++) e[i]=sat((e[i]-0.5f)*p.contrast+0.5f);
  float l=lum(e); for(int i=0;i<3;i++) e[i]=sat(l+(e[i]-l)*p.saturation);
  float dx=u-0.5f,dy=v-0.5f; for(int i=0;i<3;i++){ e[i]*=1.f-p.vignette*(dx*dx+dy*dy)*1.6f; e[i]=std::pow(e[i],1.f/p.gamma); }
  V4 r; float luma=p.writeLuma? e[0]*0.299f+e[1]*0.587f+e[2]*0.114f : 1.f; for(int i=0;i<3;i++) r.v[i]=p.outputLinear? fromSRGB(e[i]) : e[i]; r.v[3]=luma; return r; }
V4 refBloomDown(const std::vector<V4>& t,float u,float v){   // fs_bloom_down: 13-tap, texel = 1/size, sampler nearest (taps land on texel centres)
  float tx=1.f/W,ty=1.f/H; auto S=[&](float dx,float dy){ return texN(t,u+tx*dx,v+ty*dy); };
  V4 a=S(-2,-2),b=S(0,-2),c=S(2,-2),d=S(-1,-1),e=S(1,-1),g=S(-2,0),h=S(0,0),i=S(2,0),j=S(-1,1),k=S(1,1),l=S(-2,2),m=S(0,2),n=S(2,2); V4 r;
  for(int z=0;z<3;z++) r.v[z]=(d.v[z]+e.v[z]+j.v[z]+k.v[z])*0.125f+(a.v[z]+b.v[z]+g.v[z]+h.v[z])*0.03125f+(b.v[z]+c.v[z]+h.v[z]+i.v[z])*0.03125f+(g.v[z]+h.v[z]+l.v[z]+m.v[z])*0.03125f+(h.v[z]+i.v[z]+m.v[z]+n.v[z])*0.03125f;
  r.v[3]=1.f; return r; }
struct FxP{ float texel[4]; float subpix,edgeThreshold,edgeThresholdMin,pad; };
V4 refFxaa(const FxP& p,const std::vector<V4>& tx_,float u,float v){   // fs_fxaa, bilinear sampler
  auto S=[&](float x,float y){ return texL(tx_,x,y); }; float tx=p.texel[0],ty=p.texel[1];
  float lM=S(u,v).v[3],lN=S(u,v-ty).v[3],lS=S(u,v+ty).v[3],lE=S(u+tx,v).v[3],lW=S(u-tx,v).v[3];
  float lMax=std::max(lM,std::max(std::max(lN,lS),std::max(lE,lW))),lMin=std::min(lM,std::min(std::min(lN,lS),std::min(lE,lW))),range=lMax-lMin; V4 m=S(u,v); V4 r; r.v[3]=1.f;
  if(range<std::max(p.edgeThresholdMin,lMax*p.edgeThreshold)){ for(int i=0;i<3;i++) r.v[i]=fromSRGB(m.v[i]); return r; }
  float lNW=S(u-tx,v-ty).v[3],lNE=S(u+tx,v-ty).v[3],lSW=S(u-tx,v+ty).v[3],lSE=S(u+tx,v+ty).v[3];
  float eH=std::fabs(lNW+lNE-2*lN)+2*std::fabs(lW+lE-2*lM)+std::fabs(lSW+lSE-2*lS), eV=std::fabs(lNW+lSW-2*lW)+2*std::fabs(lN+lS-2*lM)+std::fabs(lNE+lSE-2*lE);
  bool hz=eH>=eV; float l1=hz?lN:lW,l2=hz?lS:lE,g1=std::fabs(l1-lM),g2=std::fabs(l2-lM); float stepLen=hz?ty:tx,lLocal;
  if(g1>=g2){ stepLen=-stepLen; lLocal=0.5f*(l1+lM); } else lLocal=0.5f*(l2+lM);
  float gS=0.25f*std::max(g1,g2); float cu=u,cv=v; if(hz) cv+=stepLen*0.5f; else cu+=stepLen*0.5f; float ox=hz?tx:0,oy=hz?0:ty;
  float u1=cu-ox,v1=cv-oy,u2=cu+ox,v2=cv+oy; float e1=S(u1,v1).v[3]-lLocal,e2=S(u2,v2).v[3]-lLocal; bool d1=std::fabs(e1)>=gS,d2=std::fabs(e2)>=gS;
  const float qual[12]={1,1,1,1,1,1.5f,2,2,2,2,4,8};
  for(int i=0;i<12&&!(d1&&d2);i++){ if(!d1){ u1-=ox*qual[i]; v1-=oy*qual[i]; e1=S(u1,v1).v[3]-lLocal; d1=std::fabs(e1)>=gS; } if(!d2){ u2+=ox*qual[i]; v2+=oy*qual[i]; e2=S(u2,v2).v[3]-lLocal; d2=std::fabs(e2)>=gS; } }
  float dist1=hz?u-u1:v-v1,dist2=hz?u2-u:v2-v; bool c1=dist1<dist2; float dist=std::min(dist1,dist2),span=dist1+dist2; bool corr=((c1?e1:e2)<0.f)!=(lM<lLocal);
  float po=corr? -dist/span+0.5f : 0.f; float avg=(2*(lN+lS+lE+lW)+lNW+lNE+lSW+lSE)/12.f; float sub=sat(std::fabs(avg-lM)/range); sub=(-2*sub+3)*sub*sub; float so=sub*sub*p.subpix; float o=std::max(po,so);
  float fu=u,fv=v; if(hz) fv+=o*stepLen; else fu+=o*stepLen; V4 f=S(fu,fv); for(int i=0;i<3;i++) r.v[i]=fromSRGB(f.v[i]); return r; }

int compare(const char* name,const std::vector<V4>& gpu,const std::vector<V4>& ref,float tol){
  double maxErr=0; int worst=0; for(size_t i=0;i<gpu.size();i++) for(int k=0;k<4;k++){ double e=std::fabs((double)gpu[i].v[k]-ref[i].v[k]); if(!(e<=maxErr)){ maxErr=e; worst=(int)i; } if(std::isnan(gpu[i].v[k])) maxErr=1e9; }
  double mean=0; for(auto& g:gpu) mean+=g.v[0]+g.v[1]+g.v[2]; mean/=gpu.size()*3; bool ok=maxErr<=tol&&mean>1e-3; std::printf("%-28s mean rgb %.3f, max abs error %.3g (tol %.3g) at pixel %d  %s\n",name,mean,maxErr,(double)tol,worst,ok?"PASS":"FAIL"); return ok?0:1; }
}
int main(int argc,char** argv){
  if(argc<2){ std::printf("usage: shader_exec_test <spv dir>\n"); return 1; } spvDir=argv[1];
  VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.apiVersion=VK_API_VERSION_1_1; VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ici.pApplicationInfo=&ai;
  if(vkCreateInstance(&ici,nullptr,&inst)!=VK_SUCCESS){ std::printf("SKIP: no Vulkan instance\n"); return 77; }
  uint32_t n=0; vkEnumeratePhysicalDevices(inst,&n,nullptr); if(!n){ std::printf("SKIP: no Vulkan device\n"); return 77; } std::vector<VkPhysicalDevice> pds(n); vkEnumeratePhysicalDevices(inst,&n,pds.data()); pd=pds[0];
  VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(pd,&props); std::printf("device: %s (Vulkan %u.%u)\n",props.deviceName,VK_VERSION_MAJOR(props.apiVersion),VK_VERSION_MINOR(props.apiVersion)); vkGetPhysicalDeviceMemoryProperties(pd,&memp);
  uint32_t qn=0; vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,nullptr); std::vector<VkQueueFamilyProperties> qp(qn); vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,qp.data()); qfam=0; for(uint32_t i=0;i<qn;i++) if(qp[i].queueFlags&VK_QUEUE_GRAPHICS_BIT){ qfam=i; break; }
  float prio=1.f; VkDeviceQueueCreateInfo dq{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; dq.queueFamilyIndex=qfam; dq.queueCount=1; dq.pQueuePriorities=&prio; VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dci.queueCreateInfoCount=1; dci.pQueueCreateInfos=&dq;
  VK(vkCreateDevice(pd,&dci,nullptr,&dev)); vkGetDeviceQueue(dev,qfam,0,&q); VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; cpi.queueFamilyIndex=qfam; VK(vkCreateCommandPool(dev,&cpi,nullptr,&pool));
  // descriptor set layouts: set 0 empty (vertex shader of the fullscreen triangle has no resources), 1 = UBO @0, 2 = sampled images @0,@1, 3 = sampler @0 (README.md)
  VkDescriptorSetLayoutBinding b1{0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}, b2[2]={{0,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}}, b3{0,VK_DESCRIPTOR_TYPE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; VK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&dsl[0]));
  li.bindingCount=1; li.pBindings=&b1; VK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&dsl[1])); li.bindingCount=2; li.pBindings=b2; VK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&dsl[2])); li.bindingCount=1; li.pBindings=&b3; VK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&dsl[3]));
  VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pli.setLayoutCount=4; pli.pSetLayouts=dsl; VK(vkCreatePipelineLayout(dev,&pli,nullptr,&play));
  VkAttachmentDescription ad{}; ad.format=VK_FORMAT_R32G32B32A32_SFLOAT; ad.samples=VK_SAMPLE_COUNT_1_BIT; ad.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE; ad.storeOp=VK_ATTACHMENT_STORE_OP_STORE; ad.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE; ad.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
  ad.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; ad.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; VkAttachmentReference ar{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}; VkSubpassDescription sp{}; sp.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS; sp.colorAttachmentCount=1; sp.pColorAttachments=&ar;
  VkRenderPassCreateInfo rpi{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO}; rpi.attachmentCount=1; rpi.pAttachments=&ad; rpi.subpassCount=1; rpi.pSubpasses=&sp; VK(vkCreateRenderPass(dev,&rpi,nullptr,&rp));
  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; sci.addressModeU=sci.addressModeV=sci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; sci.maxLod=0.f; sci.magFilter=sci.minFilter=VK_FILTER_NEAREST; VK(vkCreateSampler(dev,&sci,nullptr,&sampNearest)); sci.magFilter=sci.minFilter=VK_FILTER_LINEAR; VK(vkCreateSampler(dev,&sci,nullptr,&sampLinear));
  vsMod=mod("vs_fullscreen");
  // deterministic inputs
  std::vector<V4> hdr(W*H),bloom(W*H),ldr(W*H),zero(W*H); uint32_t s=12345u; auto rnd=[&]{ s=s*1664525u+1013904223u; return (float)(s>>8)/16777216.f; };
  for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++){ V4& h=hdr[y*W+x]; h={{rnd()*4.f,rnd()*2.f,rnd(),1.f}}; bloom[y*W+x]={{rnd()*0.5f,rnd()*0.5f,rnd()*0.5f,1.f}}; zero[y*W+x]={{0,0,0,0}};
    float edge=((int)x-(int)y*1/2>12)?0.9f:0.1f; if(x==5&&y==20) edge=0.95f; V4& l=ldr[y*W+x]; l={{edge,edge*0.8f,edge*0.6f,0}}; l.v[3]=l.v[0]*0.299f+l.v[1]*0.587f+l.v[2]*0.114f; }
  int fails=0; const float inv=1.f;
  for(uint32_t mapper=0;mapper<2;mapper++){
    ToneP p{1.3f,1.05f,1.1f,0.9f,1.0f,0.2f,0.5f,mapper,{1,0.95f,0.9f,1},{1,1,1,1},{1.f/W,1.f/H,0,0},0,1,{0,0}}; (void)inv;
    auto g=runFragment("fs_tonemap",&p,sizeof p,hdr,bloom,false); std::vector<V4> r(W*H);
    for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++) r[y*W+x]=refTonemap(p,(x+.5f)/W,(y+.5f)/H,hdr[y*W+x],bloom[y*W+x]);
    fails+=compare(mapper==0?"fs_tonemap (ACES)":"fs_tonemap (Reinhard-luma)",g,r,2e-3f); }
  { float bp[8]={0.5f,0.1f,0.7f,1.f,1.f/W,1.f/H,0,0}; auto g=runFragment("fs_bloom_down",bp,sizeof bp,hdr,zero,false); std::vector<V4> r(W*H);
    for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++) r[y*W+x]=refBloomDown(hdr,(x+.5f)/W,(y+.5f)/H); fails+=compare("fs_bloom_down (13-tap blur)",g,r,2e-3f); }
  { FxP p{{1.f/W,1.f/H,0,0},0.75f,0.166f,0.0833f,0}; auto g=runFragment("fs_fxaa",&p,sizeof p,ldr,zero,true); std::vector<V4> r(W*H);
    for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++) r[y*W+x]=refFxaa(p,ldr,(x+.5f)/W,(y+.5f)/H);
    int changed=0; for(uint32_t i=0;i<W*H;i++) if(std::fabs(r[i].v[0]-fromSRGB(ldr[i].v[0]))>1e-3f) changed++; std::printf("fxaa: reference modifies %d of %u pixels (edge path exercised)\n",changed,W*H);
    if(changed==0){ std::printf("FAIL: test image does not exercise FXAA edges\n"); fails++; } fails+=compare("fs_fxaa",g,r,5e-3f); }
  std::printf(fails?"shader_exec_test: FAILED (%d)\n":"shader_exec_test: all passed\n",fails); return fails?1:0; }
