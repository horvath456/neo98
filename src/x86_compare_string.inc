// SPDX-License-Identifier: GPL-2.0-or-later
#include "win98_compare_string.h"
namespace X86 {
unsigned Application::CompareStringApi(const unsigned*a) {
 // public byte probes. Native page access replaces the x86 SEH
 // boundary; failing memory access is not claimed as original SEH dispatch.
 if(!a[2]||!a[4]||!virtual_memory.Access(a[2],1,false)||!virtual_memory.Access(a[4],1,false)) {last_error=87;return 0;}
 if(!InitializeNls())return 0;
 struct E:CharacterTypeEnvironment {
  unsigned reads=0,page=1252,pairs=0,pairCount=0,triples=0,tripleCount=0;
  bool backwards=false,overridden=false,compressing=false,doubling=false;
  // The weights of a locale with a sort order of its own: those of the code
  // page with the locale's entries put over them, as KERNEL32 builds the
  // table of such a locale (per entry the character, the low word of its
  // weight and the two high bytes).
  unsigned weights[256]{};
  explicit E(Application&a):CharacterTypeEnvironment(a){}
  unsigned LookupLocale(unsigned lcid) {
   if(lcid==0x409)return CharacterTypeEnvironment::LookupLocale(lcid);
   const char *id=Win98Locale::SystemInfo(lcid,1),*cp=Win98Locale::SystemInfo(lcid,0x1004);
   if(!id||!cp||Win98SystemLocale::ParseHex(id)!=lcid)return 0;
   // The weights of the locale's ANSI code page, out of that page's file
   // (CP_1251.NLS for Russian), which has its own list of sort orders.
   page=Win98SystemLocale::ParseDecimal(cp);
   const auto *t=tables.CodePage(page);if(!t)return 0;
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
    if(word(at+12)){Unsupported("CompareStringA locale descriptor DWORD 3 is not installed");return 0;}
    backwards=word(at)!=0;
    if(word(at+4)){
     compressing=true;doubling=word(at+8)!=0;
     pairs=at+t->Half(at+20)*2;pairCount=t->Half(at+22);
     triples=at+pairCount*8;tripleCount=t->Half(at+24);
    }
    if(const unsigned entries=t->Half(at+18)){
     const unsigned table=t->Offset(13);
     for(unsigned c=0;c<256;++c)weights[c]=t->Half(table+c*4)|(t->Half(table+c*4+2)<<16);
     for(unsigned k=0,e=at+t->Half(at+16)*2;k<entries&&k<256;++k,e+=6)
      weights[t->Half(e)&255]=t->Half(e+2)|(t->Half(e+4)<<16);
     overridden=true;
    }
    break;
   }
   return 0xfff00000u|lcid;
  }
  const Win98Nls::Table *Table(unsigned descriptor){
   return (descriptor&0xfff00000u)==0xfff00000u?tables.CodePage(page):CharacterTypeEnvironment::Table(descriptor);
  }
  bool Backward(unsigned descriptor){return (descriptor&0xfff00000u)==0xfff00000u&&backwards;}
  bool Compressions(unsigned descriptor){return (descriptor&0xfff00000u)==0xfff00000u&&compressing;}
  bool Doubled(unsigned descriptor){return Compressions(descriptor)&&doubling;}
  // The weight of the pair (third 0) or triple of letters, or 0.
  unsigned Compressed(unsigned descriptor,unsigned first,unsigned second,unsigned third){
   const auto*t=Table(descriptor);if(!t||!Compressions(descriptor))return 0;
   if(third){
    for(unsigned k=0,e=triples;k<tripleCount;++k,e+=12)
     if(t->Half(e)==first&&t->Half(e+2)==second&&t->Half(e+4)==third)return t->Half(e+8)|(t->Half(e+10)<<16);
    return 0;
   }
   for(unsigned k=0,e=pairs;k<pairCount;++k,e+=8)
    if(t->Half(e)==first&&t->Half(e+2)==second)return t->Half(e+4)|(t->Half(e+6)<<16);
   return 0;
  }
  bool FastTable(unsigned descriptor) {return Table(descriptor)!=nullptr;}
  bool Aborted() const {return app.state==Failed;}
  unsigned Read8(unsigned p) {
   if(app.state==Failed)return 0;
   if(++reads>8388608) {Unsupported("Native CompareStringA read budget exceeded");return 0;}
   unsigned char c=0;if(!app.Read(p,&c,1))return 0;return c;
  }
  unsigned Weight(unsigned descriptor,unsigned c) {
   if(overridden&&(descriptor&0xfff00000u)==0xfff00000u)return weights[c&255];
   const auto*t=Table(descriptor);unsigned offset=t->Offset(13)+(c&255)*4;
   return t->Half(offset)|(t->Half(offset+2)<<16);
  }
  unsigned SystemWeight(unsigned c) {return Weight(SystemTable(),c);}
  unsigned Expansion(unsigned descriptor,unsigned index,unsigned part) {
   const auto*t=Table(descriptor);return t->Half(t->Offset(14)+index*4+part*2)&255;
  }
  void Error(unsigned code) {if(app.state!=Failed)app.last_error=code;}
  void Unsupported(const char*reason) {app.last_error=120;app.Fail(reason);}
 }e(*this);
 unsigned result=Win98CompareString::Compare(e,a[0],a[1],a[2],a[3],a[4],a[5]);
 return state==Failed?0:result;
}
}
