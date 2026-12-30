// SPDX-License-Identifier: GPL-2.0-or-later
#include "win_image.h"
#include <stdlib.h>
#include <string.h>
#include "win98_animated_cursor.h"
namespace WinImage {
void*Image::operator new(__SIZE_TYPE__ n) noexcept{return malloc(n);}
void Image::operator delete(void*p) noexcept{free(p);}
Image::~Image(){free(color);free(mask);}
namespace {
unsigned Word(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
unsigned Long(const unsigned char *p) { return Word(p) | Word(p + 2) << 16; }
} // namespace
bool Image::DecodeIcon(const unsigned char *p, unsigned size, unsigned cx,
                       unsigned cy) {
  failure=13;
  if(!p||size<12)return false;
  const bool core=Long(p)==12;const unsigned header=core?12:40,palette_entry=core?3:4;
  if((!core&&(Long(p)!=40||size<40||Long(p+16)))||Word(p+(core?8:12))!=1)return false;
  unsigned w=core?Word(p+4):Long(p+4),h=core?Word(p+6):Long(p+8),bpp=Word(p+(core?10:14)),colors=core?0:Long(p+32);
  if (!w || w > 256 || !h || h > 512 || (h & 1) ||
      (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32))
    return false;
  h /= 2;
  if (!cx)
    cx = w;
  if (!cy)
    cy = h;
  if (cx > 256 || cy > 256)
    return false;
  if (bpp <= 8) {
    if (!colors)
      colors = 1u << bpp;
    if (colors > 1u << bpp)
      return false;
  } else if (colors)
    return false;
  unsigned pitch = ((w * bpp + 31) / 32) * 4, mask_pitch = ((w + 31) / 32) * 4,
           offset = header + colors * palette_entry;
  if (offset > size || h * pitch > size - offset ||
      h * mask_pitch > size - offset - h * pitch)
    return false;
  auto *pixels=static_cast<unsigned*>(malloc(w*h*sizeof(unsigned))),*and_mask=static_cast<unsigned*>(malloc(w*h*sizeof(unsigned)));
  if(!pixels||!and_mask){free(pixels);free(and_mask);failure=8;return false;}
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x) {
      const unsigned sy = h - 1 - y;
      const auto *row = p + offset + sy * pitch;
      unsigned value = 0;
      if (bpp <= 8) {
        unsigned bit = x * bpp, index = (row[bit / 8] >> (8 - bpp - bit % 8)) &
                                        ((1u << bpp) - 1);
        if (index >= colors) {
          free(pixels);
          free(and_mask);
          return false;
        }
        const auto *entry=p+header+index*palette_entry;value=entry[0]|unsigned(entry[1])<<8|unsigned(entry[2])<<16;
      } else {
        row += x * (bpp / 8);
        value = row[0] | (unsigned)row[1] << 8 | (unsigned)row[2] << 16;
      }
      pixels[y * w + x] = value;
      and_mask[y * w + x] =
          (p[offset + h * pitch + sy * mask_pitch + x / 8] & (128 >> (x & 7)))
              ? 0xffffffffu
              : 0;
    }
  free(color);
  free(mask);
  color = pixels;
  mask = and_mask;
  width = w;
  height = h;
  monochrome = bpp == 1;
  failure=0;
  return (cx == w && cy == h) || Copy(*this, cx, cy);
}
// USER stretches the mask of an icon with BLACKONWHITE: where a smaller image
// puts several pixels into one, that one is opaque as soon as one of them was.
// The colour comes from such a pixel here, so that no thin line of a 32x32
// icon is lost at 16x16: the check boxes of QuickTime 6.5 are drawn that way.
bool Image::Copy(const Image &other, unsigned cx, unsigned cy) {
  failure=13;
  if (!other.color || !other.mask)
    return false;
  if (!cx)
    cx = other.width;
  if (!cy)
    cy = other.height;
  if (!cx || !cy || cx > 256 || cy > 256)
    return false;
  auto *pixels=static_cast<unsigned*>(malloc(cx*cy*sizeof(unsigned))),*and_mask=static_cast<unsigned*>(malloc(cx*cy*sizeof(unsigned)));
  if(!pixels||!and_mask){free(pixels);free(and_mask);failure=8;return false;}
  for (unsigned y = 0; y < cy; ++y)
    for (unsigned x = 0; x < cx; ++x) {
      const unsigned left = x * other.width / cx, top = y * other.height / cy;
      unsigned i = top * other.width + left;
      if (other.mask[i]) {
        const unsigned right = (x + 1) * other.width / cx, bottom = (y + 1) * other.height / cy;
        for (unsigned row = top, found = 0; row < bottom && !found; ++row)
          for (unsigned column = left; column < right; ++column)
            if (!other.mask[row * other.width + column]) {
              i = row * other.width + column;
              found = 1;
              break;
            }
      }
      pixels[y * cx + x] = other.color[i];
      and_mask[y * cx + x] = other.mask[i];
    }
  free(color);
  free(mask);
  color = pixels;
  mask = and_mask;
  width = cx;
  height = cy;
  monochrome = other.monochrome;
  failure=0;
  return true;
}
bool Image::Draw(Gdi::HDC dc, int x, int y, unsigned flags) const {
  if (!color || !mask || !(flags & 3))
    return false;
  bool result = true;
  if (flags & 1) {
    auto source = Gdi::CreateSurfaceDC(
        {(unsigned char *)mask, (int)width, (int)height, (int)width * 4, 32});
    if (!source)
      return false;
    result = Gdi::BitBlt(dc, x, y, width, height, source, 0, 0,
                         (flags & 2) ? Gdi::SRCAND : Gdi::SRCCOPY);
    Gdi::DeleteDC(source);
  }
  if (flags & 2) {
    auto source = Gdi::CreateSurfaceDC(
        {(unsigned char *)color, (int)width, (int)height, (int)width * 4, 32});
    if (!source)
      return false;
    result = Gdi::BitBlt(dc, x, y, width, height, source, 0, 0,
                         (flags & 1) ? Gdi::SRCINVERT : Gdi::SRCCOPY) &&
             result;
    Gdi::DeleteDC(source);
  }
  return result;
}
void*Animation::operator new(__SIZE_TYPE__ n) noexcept{return malloc(n);}
void Animation::operator delete(void*p) noexcept{free(p);}
Animation::~Animation(){
  if(images)for(unsigned i=0;i<frames;++i)delete images[i];
  free(images);free(hot);free(sequence);free(rates);
}
bool Animation::Allocate(unsigned frame_count,unsigned step_count){
  if(!frame_count||!step_count)return false;
  images=static_cast<Image**>(calloc(frame_count,sizeof(Image*)));
  hot=static_cast<unsigned*>(calloc(frame_count,sizeof(unsigned)));
  sequence=static_cast<unsigned*>(calloc(step_count,sizeof(unsigned)));
  rates=static_cast<unsigned*>(calloc(step_count,sizeof(unsigned)));
  if(!images||!hot||!sequence||!rates)return false;
  frames=frame_count;steps=step_count;
  return true;
}
Animation *Animation::Clone() const{
  auto*copy=new Animation;
  if(!copy)return nullptr;
  if(!copy->Allocate(frames,steps)){delete copy;return nullptr;}
  memcpy(copy->hot,hot,frames*sizeof(unsigned));
  memcpy(copy->sequence,sequence,steps*sizeof(unsigned));
  memcpy(copy->rates,rates,steps*sizeof(unsigned));
  for(unsigned i=0;i<frames;++i){
    if(!images[i])continue;
    copy->images[i]=new Image;
    if(!copy->images[i]||!copy->images[i]->Copy(*images[i])){delete copy;return nullptr;}
  }
  return copy;
}
unsigned Animation::StepAt(unsigned long long elapsed) const{
  return Win98AnimatedCursor::StepAt(rates,steps,elapsed);
}
const Image *Animation::Frame(unsigned step,unsigned &hot_x,unsigned &hot_y) const{
  if(step>=steps||sequence[step]>=frames)return nullptr;
  const unsigned frame=sequence[step];
  hot_x=hot[frame]&0xffff;hot_y=hot[frame]>>16;
  return images[frame];
}
} // namespace WinImage
