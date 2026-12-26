// SPDX-License-Identifier: GPL-2.0-or-later
// The sort order of a locale, out of its ANSI code page's file.
#pragma once
#include "win98_nls.h"
namespace Win98SortOrder {
// The weights of a locale with a sort order of its own: those of the code
// page with the locale's entries put over them, as KERNEL32 builds the
// table of such a locale (per entry the character, the low word of its
// weight and the two high bytes).
struct Order {
 const Win98Nls::Table *table=nullptr;
 unsigned pairs=0,pairCount=0,triples=0,tripleCount=0;
 bool backwards=false,overridden=false,compressing=false,doubling=false;
 unsigned weights[256]{};
 // False when the record needs something that is not ported.
 bool Load(const Win98Nls::Table *t,unsigned lcid) {
  table=t;
  auto word=[&](unsigned p){return t->Half(p)|(t->Half(p+2)<<16);};
  const unsigned overrides=t->Offset(18),count=overrides?word(overrides):0;
  // Windows 98 selects the locale override in the code page's file. A
  // descriptor without remapping/compression uses the page's tables.
  // The record: DWORD 0 reverses the accents (French), DWORD 1 marks
  // pairs of letters sorted as one (Danish "aa", traditional Spanish "ch")
  // and DWORD 2 doubled pairs (Hungarian "ccs"); the word at 12h counts the
  // entries of weights, which begin at the word the one at 10h names; the
  // pairs (two letters and a weight, 8 bytes) begin at the word the one at
  // 14h names, as many as the word at 16h says. The triples (12 bytes, as
  // many as the word at 18h says) follow the pairs in the file, but KERNEL32
  // looks for them at the record's start plus eight bytes per pair, among
  // the weights, where no letters stand: Hungarian "dzs" sorts as "dz" and
  // "s" in Windows 95 and 98, and so here.
  for(unsigned i=0;i<count;++i)if(word(overrides+4+i*8)==lcid){
   const unsigned at=overrides+word(overrides+8+i*8)*2;
   if(word(at+12))return false;
   backwards=word(at)!=0;
   if(word(at+4)){
    compressing=true;doubling=word(at+8)!=0;
    pairs=at+t->Half(at+20)*2;pairCount=t->Half(at+22);
    triples=at+pairCount*8;tripleCount=t->Half(at+24);
   }
   if(const unsigned entries=t->Half(at+18)){
    const unsigned base=t->Offset(13);
    for(unsigned c=0;c<256;++c)weights[c]=t->Half(base+c*4)|(t->Half(base+c*4+2)<<16);
    for(unsigned k=0,e=at+t->Half(at+16)*2;k<entries&&k<256;++k,e+=6)
     weights[t->Half(e)&255]=t->Half(e+2)|(t->Half(e+4)<<16);
    overridden=true;
   }
   break;
  }
  return true;
 }
 unsigned Weight(unsigned c) const {
  if(overridden)return weights[c&255];
  const unsigned at=table->Offset(13)+(c&255)*4;
  return table->Half(at)|(table->Half(at+2)<<16);
 }
 // The weight of the pair (third 0) or triple of letters, or 0.
 unsigned Compressed(unsigned first,unsigned second,unsigned third) const {
  if(!compressing)return 0;
  if(third){
   for(unsigned k=0,e=triples;k<tripleCount;++k,e+=12)
    if(table->Half(e)==first&&table->Half(e+2)==second&&table->Half(e+4)==third)
     return table->Half(e+8)|(table->Half(e+10)<<16);
   return 0;
  }
  for(unsigned k=0,e=pairs;k<pairCount;++k,e+=8)
   if(table->Half(e)==first&&table->Half(e+2)==second)return table->Half(e+4)|(table->Half(e+6)<<16);
  return 0;
 }
};
}
