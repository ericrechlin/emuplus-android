// SPDX-License-Identifier: GPL-2.0-or-later
#include "PrinterInk.h"
#include "PrinterPaper.h"
#include <algorithm>
#include <cmath>

namespace printer {
namespace {
int endRow(Frame f, PrintPass pass, int scroll) {
    RECT r=f.outlet();
    int capacity=MulDiv(r.bottom,paperDots,r.right-r.left);
    return pass.rows-std::clamp(scroll,0,std::max(0,pass.rows-capacity));
}
// Three-lobe separable Lanczos. Widen the kernel when reducing the receipt
// so all contributing dots are included. Out-of-bounds samples are paper.
struct Kernel { int first; std::vector<float> weight; };
double sinc(double x) {
    if (std::abs(x)<1e-9) return 1;
    double t=x*3.14159265358979323846;
    return std::sin(t)/t;
}
Kernel kernel(double center, double scale) {
    double filter=std::min(1.0,scale);
    int first=int(std::ceil(center-3/filter)), last=int(std::floor(center+3/filter));
    Kernel k{first,{}};
    double sum=0;
    for (int n=first;n<=last;++n) {
        double d=(n-center)*filter;
        double weight=sinc(d)*sinc(d/3);
        k.weight.push_back(float(weight));
        sum+=weight;
    }
    for (auto &w:k.weight) w=float(w/sum);
    return k;
}
uint32_t mix(uint32_t a,uint32_t b,int amount) {
    uint32_t result=0xff000000;
    for (int shift:{0,8,16}) {
        int first=(a>>shift)&255, second=(b>>shift)&255;
        result|=uint32_t((first*(255-amount)+second*amount+127)/255)<<shift;
    }
    return result;
}
void renderPaper(Frame f, uint32_t *dst, RECT clip,
                 const CGraph &g, PrintPass pass, int end) {
    RECT outlet=f.outlet();
    int width=outlet.right-outlet.left;
    COLORREF color=g.m_rgbTextColor;
    uint32_t ink=0xff000000u | RGB(GetBValue(color),GetGValue(color),GetRValue(color));
    if (width%paperDots==0) {
        // The six-dot margin and the feed endpoint are device-pixel edges.
        int n=width/paperDots;
        for (int y=clip.top;y<clip.bottom;++y) {
            int row=end-1-(outlet.bottom-1-y)/n;
            int columns=row>=pass.rows-bandRows ? pass.columns : g.Width();
            for (int x=clip.left;x<clip.right;++x) {
                int col=(x-outlet.left)/n-6;
                dst[size_t(y)*f.w+x]=(col>=0 && col<columns && g.Ink(col,row)) ? ink : 0xffffffffu;
            }
        }
        return;
    }
    double scale=double(width)/paperDots;
    int w=clip.right-clip.left;
    std::vector<Kernel> horizontal, vertical;
    for (int x=clip.left;x<clip.right;++x)
        horizontal.push_back(kernel((x+0.5-outlet.left)/scale-6.5,scale));
    for (int y=clip.top;y<clip.bottom;++y)
        vertical.push_back(kernel(end+(y+0.5-outlet.bottom)/scale-0.5,scale));
    int first=vertical.front().first;
    int last=vertical.back().first+int(vertical.back().weight.size());
    std::vector<float> filtered(size_t(last-first)*w);
    for (int row=std::max(0,first);row<std::min(last,pass.rows);++row) {
        int columns=row>=pass.rows-bandRows ? pass.columns : g.Width();
        for (int x=0;x<w;++x) {
            const Kernel &k=horizontal[x];
            float sum=0;
            for (size_t i=0;i<k.weight.size();++i) {
                int col=k.first+int(i);
                if (col>=0 && col<columns && g.Ink(col,row)) sum+=k.weight[i];
            }
            filtered[size_t(row-first)*w+x]=sum;
        }
    }
    for (int y=clip.top;y<clip.bottom;++y) {
        const Kernel &k=vertical[y-clip.top];
        for (int x=0;x<w;++x) {
            float sum=0;
            for (size_t i=0;i<k.weight.size();++i)
                sum+=k.weight[i]*filtered[(k.first-first+i)*w+x];
            size_t at=size_t(y)*f.w+x+clip.left;
            dst[at]=mix(0xffffff,ink,int(std::lround(255*std::clamp(sum,0.f,1.f))));
        }
    }
}
void blendCover(Frame f, const Face &face, uint32_t *dst, RECT clip, int outletBottom) {
    int lip=f.rect(0,680,0,0).top;
    // Apply the tint in device pixels after the paper dots have been laid out.
    for (int y=std::max(int(clip.top),lip);y<clip.bottom;++y) {
        int glaze=60+95*(y-lip)/std::max(1,outletBottom-lip);
        for (int x=clip.left;x<clip.right;++x) {
            size_t at=size_t(y)*f.w+x;
            dst[at]=mix(dst[at],face.pixels[at],glaze);
        }
    }
}
}
RECT paperBounds(Frame f, PrintPass pass, int scroll) {
    RECT r=f.outlet();
    r.top=std::max(0L,r.bottom-MulDiv(endRow(f,pass,scroll),r.right-r.left,paperDots));
    return r;
}
void compose(Frame f, const Face &face, uint32_t *dst, RECT dirty,
             const CGraph &g, PrintPass pass, int scroll) {
    for (int y=dirty.top;y<dirty.bottom;++y) {
        size_t offset=size_t(y)*f.w+dirty.left;
        std::copy_n(face.pixels.data()+offset,dirty.right-dirty.left,dst+offset);
    }
    RECT bounds=paperBounds(f,pass,scroll), clip;
    if (IntersectRect(&clip,&bounds,&dirty)) {
        renderPaper(f,dst,clip,g,pass,endRow(f,pass,scroll));
        blendCover(f,face,dst,clip,bounds.bottom);
    }
    RECT head=f.head(pass.head), parked=f.head(0);
    int width=parked.right-parked.left;
    head.right=head.left+width;
    if (IntersectRect(&clip,&head,&dirty)) {
        for (int y=clip.top;y<clip.bottom;++y) for (int x=clip.left;x<clip.right;++x) {
            uint32_t src=face.headPixels[(y-head.top)*width+x-head.left];
            size_t at=size_t(y)*f.w+x;
            if (src>>24) dst[at]=mix(dst[at],mix(src,face.pixels[at],48),int(src>>24));
        }
    }
}
}
