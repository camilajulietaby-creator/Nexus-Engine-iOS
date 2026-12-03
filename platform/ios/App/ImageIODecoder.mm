// UNVERIFIED: written on Linux, never compiled. First real check = CI job `ios-app` on macOS.
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include "ImageIODecoder.h"
namespace nx::platform {
bool decodeWithImageIO(const uint8_t* data,size_t size,nx::Image& out,std::string* err){
  CFDataRef cf=CFDataCreate(kCFAllocatorDefault,data,(CFIndex)size);
  CGImageSourceRef src=cf?CGImageSourceCreateWithData(cf,nullptr):nullptr; if(cf) CFRelease(cf);
  if(!src){ if(err)*err="ImageIO: unsupported data"; return false; }
  CGImageRef img=CGImageSourceCreateImageAtIndex(src,0,nullptr); CFRelease(src);
  if(!img){ if(err)*err="ImageIO: cannot decode image"; return false; }
  const size_t w=CGImageGetWidth(img), h=CGImageGetHeight(img);
  if(!w||!h||w>16384||h>16384){ CGImageRelease(img); if(err)*err="ImageIO: unsupported dimensions"; return false; }
  out.width=(uint32_t)w; out.height=(uint32_t)h; out.pixels.assign(w*h*4,0);
  CGColorSpaceRef cs=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef ctx=CGBitmapContextCreate(out.pixels.data(),w,h,8,w*4,cs,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(cs);
  if(!ctx){ CGImageRelease(img); out=nx::Image{}; if(err)*err="ImageIO: bitmap context failed"; return false; }
  CGContextSetBlendMode(ctx,kCGBlendModeCopy);
  CGContextDrawImage(ctx,CGRectMake(0,0,(CGFloat)w,(CGFloat)h),img);   // buffer row 0 = top of the image
  CGContextRelease(ctx); CGImageRelease(img);
  for(size_t i=0;i<w*h;i++){ uint8_t* p=&out.pixels[i*4]; const uint32_t a=p[3];   // CoreGraphics only offers premultiplied RGBA
    if(a&&a<255) for(int c=0;c<3;c++) p[c]=(uint8_t)std::min<uint32_t>(255,(p[c]*255u+a/2)/a); }
  return true;
}
}
