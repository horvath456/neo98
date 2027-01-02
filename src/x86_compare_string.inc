// SPDX-License-Identifier: GPL-2.0-or-later
#include "win98_compare_string.h"
#include "win98_sort_order.h"
namespace X86 {
unsigned Application::CompareStringApi(const unsigned*a,bool *fault) {
 // public byte probes. Native page access replaces the x86 SEH
 // boundary; failing memory access is not claimed as original SEH dispatch.
 if(!a[2]||!a[4]||!virtual_memory.Access(a[2],1,false)||!virtual_memory.Access(a[4],1,false)) {if(fault)*fault=true;last_error=87;return 0;}
 if(!InitializeNls())return 0;
 struct E:CharacterTypeEnvironment {
  unsigned reads=0,page=1252;
  bool *fault;
  // The order of the locale asked for last. A sort asks for the same one
  // with every compare, and Load reads the whole table of the code page.
  struct Loaded {const Win98Nls::Table *table=nullptr;unsigned lcid=0;Win98SortOrder::Order order;};
  static Loaded &Last(){static thread_local Loaded last;return last;}
  const Win98SortOrder::Order *order=nullptr;
  E(Application&a,bool *f):CharacterTypeEnvironment(a),fault(f){}
  unsigned LookupLocale(unsigned lcid) {
   if(lcid==SystemLocale())return CharacterTypeEnvironment::LookupLocale(lcid);
   const char *id=Win98Locale::SystemInfo(lcid,1),*cp=Win98Locale::SystemInfo(lcid,0x1004);
   if(!id||!cp||Win98SystemLocale::ParseHex(id)!=lcid)return 0;
   // The weights of the locale's ANSI code page, out of that page's file
   // (CP_1251.NLS for Russian), which has its own list of sort orders.
   page=Win98SystemLocale::ParseDecimal(cp);
   const auto *t=tables.CodePage(page);if(!t)return 0;
   auto &last=Last();
   if(last.table!=t||last.lcid!=lcid){
    last.table=nullptr;last.order=Win98SortOrder::Order();
    if(!last.order.Load(t,lcid)){Unsupported("CompareStringA locale descriptor DWORD 3 is not installed");return 0;}
    last.table=t;last.lcid=lcid;
   }
   order=&last.order;
   return 0xfff00000u|lcid;
  }
  // The locale of the system can have an order of its own too (Spanish).
  unsigned SystemTable(){return LookupLocale(SystemLocale());}
  const Win98Nls::Table *Table(unsigned descriptor){
   return (descriptor&0xfff00000u)==0xfff00000u?tables.CodePage(page):CharacterTypeEnvironment::Table(descriptor);
  }
  static bool Own(unsigned descriptor){return (descriptor&0xfff00000u)==0xfff00000u;}
  bool Multibyte(unsigned descriptor){const auto *t=Table(descriptor);return t&&t->Multibyte();}
  bool LocaleLead(unsigned descriptor,unsigned byte){const auto *t=Table(descriptor);return t&&t->Lead(byte);}
  bool Backward(unsigned descriptor){return Own(descriptor)&&order->backwards;}
  bool Compressions(unsigned descriptor){return Own(descriptor)&&order->compressing;}
  bool Doubled(unsigned descriptor){return Compressions(descriptor)&&order->doubling;}
  unsigned Compressed(unsigned descriptor,unsigned first,unsigned second,unsigned third){
   return Compressions(descriptor)?order->Compressed(first,second,third):0;
  }
  bool FastTable(unsigned descriptor) {return Table(descriptor)!=nullptr;}
  bool Aborted() const {return app.state==Failed;}
  unsigned Read8(unsigned p) {
   if(app.state==Failed)return 0;
   unsigned char c=0;
   // lstrcmp has always compared strings of any length, and its original
   // ends a compare at a page that cannot be read.
   if(fault) {
    const unsigned char *readable=app.cpu->page_read;
    if(*fault||(!(readable&&readable[p>>12])&&!app.virtual_memory.Access(p,1,false))||!app.Read(p,&c,1)) {*fault=true;return 0;}
    return c;
   }
   if(++reads>8388608) {Unsupported("Native CompareStringA read budget exceeded");return 0;}
   if(!app.Read(p,&c,1))return 0;return c;
  }
  unsigned Weight(unsigned descriptor,unsigned c) {
   if(Own(descriptor))return order->Weight(c);
   const auto*t=Table(descriptor);unsigned offset=t->Offset(13)+(c&255)*4;
   return t->Half(offset)|(t->Half(offset+2)<<16);
  }
  // Asked only whether the character has a primary weight, which no order of
  // a locale changes; SystemTable() would replace the order being compared in.
  unsigned SystemWeight(unsigned c) {return Weight(CharacterTypeEnvironment::SystemTable(),c);}
  unsigned Expansion(unsigned descriptor,unsigned index,unsigned part) {
   const auto*t=Table(descriptor);return t->Half(t->Offset(14)+index*4+part*2)&255;
  }
  void Error(unsigned code) {if(app.state!=Failed)app.last_error=code;}
  void Unsupported(const char*reason) {app.last_error=120;app.Fail(reason);}
 }e(*this,fault);
 unsigned result=Win98CompareString::Compare(e,a[0],a[1],a[2],a[3],a[4],a[5]);
 return state==Failed?0:result;
}
}
