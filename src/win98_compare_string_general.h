// SPDX-License-Identifier: GPL-2.0-or-later
// KERNEL32 general comparison using installed NLS weights. The input
// lengths count bytes, even when a CP936 character occupies two.
#pragma once
namespace Win98CompareString {
template<class E> auto Backward(E &e,unsigned table,int)->decltype(e.Backward(table)){return e.Backward(table);}
template<class E> bool Backward(E &,unsigned,long){return false;}
// A locale whose letters sort in pairs or triples as one (Danish "aa",
// Hungarian "dzs"): the provider names the weight of a pair or triple, or 0.
template<class E> auto Compressions(E &e,unsigned table,int)->decltype(e.Compressions(table)){return e.Compressions(table);}
template<class E> bool Compressions(E &,unsigned,long){return false;}
template<class E> auto Compressed(E &e,unsigned table,unsigned a,unsigned b,unsigned c,int)->decltype(e.Compressed(table,a,b,c)){return e.Compressed(table,a,b,c);}
template<class E> unsigned Compressed(E &,unsigned,unsigned,unsigned,unsigned,long){return 0;}
// Hungarian: a letter followed by the same letter takes the weight of the
// pair the second one begins ("ccs" sorts as "cs" "cs").
template<class E> auto Doubled(E &e,unsigned table,int)->decltype(e.Doubled(table)){return e.Doubled(table);}
template<class E> bool Doubled(E &,unsigned,long){return false;}

template<class E> auto Multibyte(E&e,unsigned table,int)->decltype(e.SortMultibyte(table)){return e.SortMultibyte(table);}
template<class E> bool Multibyte(E&,unsigned,long){return false;}
template<class E> auto Lead(E&e,unsigned table,unsigned c,int)->decltype(e.SortLead(table,c)){return e.SortLead(table,c);}
template<class E> bool Lead(E&,unsigned,unsigned,long){return false;}
struct BoundedCursor{
 unsigned address,remaining,saved=0,index=0;unsigned char expansion[2]{};bool expanded=false,terminated;
 unsigned table, width=1;
 BoundedCursor(unsigned p,unsigned n,unsigned descriptor=0):address(p),remaining(n),terminated(int(n)<0),table(descriptor){}
 template<class E> unsigned Byte(E&e){
  if(expanded)return expansion[index];
  const unsigned first=e.Read8(address);
  width=1;
  if((terminated||remaining>1)&&first>=128&&Lead(e,table,first,0)){
   const unsigned trail=e.Read8(address+1);
   if(trail){width=2;return (first<<8)|trail;}
  }
  return first;
 }
 template<class E> bool Has(E&e)const{if(e.Aborted())return false;return expanded||(!terminated?remaining!=0:e.Read8(address)!=0);}
 void Advance(){if(expanded){if(++index<2)return;expanded=false;address=saved;}address+=width;if(!terminated)remaining-=width;width=1;}
 template<class E> void Expand(E&e,unsigned table,unsigned pair){saved=address;index=0;expanded=true;expansion[0]=e.Expansion(table,pair,0);expansion[1]=e.Expansion(table,pair,1);}
 // The k-th code unit after the current one, 0 past the end of the string.
 template<class E> unsigned Next(E&e,unsigned k)const{
  if(expanded||(!terminated&&remaining<=k))return 0;
  for(unsigned i=1;i<=k;++i){const unsigned c=e.Read8(address+i);if(!c)return 0;if(i==k)return c;}
  return 0;
 }
};
// Pairs and triples: KERNEL32 looks at the next letters of a side whose
// weight carries the mark of a compression in its two high bits (80h: pairs,
// C0h: triples too), triples first when a side has C0h, and takes the
// weight of the first entry that matches; that side then moves past the
// letters the entry took. In a locale of doubled pairs a letter whose next
// one has the same weight and accent is looked up from that next letter and
// takes the pair's weight, but stays a single letter itself.
template<class E> void Compress(E&e,unsigned table,unsigned mask,BoundedCursor&l,BoundedCursor&r,unsigned&a,unsigned&b,unsigned&extraLeft,unsigned&extraRight){
 unsigned left=(a>>24)&0xc0,right=(b>>24)&0xc0;
 if(!left&&!right)return;
 const unsigned most=left>right?left:right;
 const bool doubled=Doubled(e,table,0);
 struct Side{unsigned first,second,third;bool twice;};
 auto letters=[&](BoundedCursor&c,unsigned weight){
  Side side{c.Byte(e),c.Next(e,1),0,false};
  if(doubled&&side.second){
   const unsigned next=e.Weight(table,side.second);
   side.twice=(next&0xffff)==(weight&0xffff)&&((next>>16)&255)==((weight>>16)&255);
  }
  if(side.twice){side.first=side.second;side.second=c.Next(e,2);side.third=side.second?c.Next(e,3):0;}
  else side.third=side.second?c.Next(e,2):0;
  return side;
 };
 const Side ls=letters(l,a),rs=letters(r,b);
 if(most==0xc0&&((left&&ls.second&&ls.third)||(right&&rs.second&&rs.third))){
  if(left&&ls.second&&ls.third){if(unsigned w=Compressed(e,table,ls.first,ls.second,ls.third,0)){a=w&mask;extraLeft=ls.twice?0:2;left=0;}}
  if(right&&rs.second&&rs.third){if(unsigned w=Compressed(e,table,rs.first,rs.second,rs.third,0)){b=w&mask;extraRight=rs.twice?0:2;right=0;}}
 }
 if(left&&ls.second){if(unsigned w=Compressed(e,table,ls.first,ls.second,0,0)){a=w&mask;extraLeft=ls.twice?0:1;}}
 if(right&&rs.second){if(unsigned w=Compressed(e,table,rs.first,rs.second,0,0)){b=w&mask;extraRight=rs.twice?0:1;}}
}
inline unsigned GeneralOrder(unsigned a,unsigned b){return a<b?1:a>b?3:2;}
template<class E> unsigned GeneralRun(E&e,unsigned table,unsigned flags,unsigned left,unsigned leftCount,unsigned right,unsigned rightCount){
 BoundedCursor l(left,leftCount,table),r(right,rightCount,table);
 const bool compressions=Compressions(e,table,0);
 // skips identical code units without reading past either
 // explicit byte count. NUL is a class0 unit in explicit-length strings.
 // Not in a locale with compressions: "aa" and "ab" differ in Danish.
 while(!compressions&&l.Has(e)&&r.Has(e)&&l.Byte(e)==r.Byte(e)){l.Advance();r.Advance();}
 if(!l.Has(e)&&!r.Has(e))return 2;
 unsigned mask=~0u,pending=(flags&2)?4:(Backward(e,table,0)?7:5);
 if(flags&1)mask&=0xe7ffffffu;if(flags&2)mask&=0xff00ffffu;
 if(flags&0x10000)mask&=0xdfffffffu;if(flags&0x20000){mask&=0xfeffffffu;if(flags&1)pending&=~4u;}
 unsigned accent=0,lettercase=0,leftPunctuation=0,rightPunctuation=0;
 bool punctuationDone=false,ignoreSymbols=(flags&4)!=0,stringSort=(flags&0x1000)!=0;
 while(l.Has(e)&&r.Has(e)){
  unsigned a=e.Weight(table,l.Byte(e))&mask,b=e.Weight(table,r.Byte(e))&mask,extraLeft=0,extraRight=0;
  if(compressions)Compress(e,table,mask,l,r,a,b,extraLeft,extraRight);
  unsigned ac=(a>>8)&255,bc=(b>>8)&255;
  if(ignoreSymbols){bool skip=false;if(ac>=6&&ac<=11){l.Advance();skip=true;}if(bc>=6&&bc<=11){r.Advance();skip=true;}if(skip)continue;}
  if(a!=b){
   if(ac==1||ac==3||bc==1||bc==3){e.Unsupported("CompareStringA combining/compression table class is not installed");return 0;}
   if((a&65535)!=(b&65535)){
    bool skipped=false;
    if(!ac){l.Advance();skipped=true;}if(!bc){r.Advance();skipped=true;}if(skipped)continue;
    if(ac==2){l.Expand(e,table,a&255);skipped=true;}
    else if(ac==6&&!stringSort){if(punctuationDone){l.Advance();skipped=true;}else if(bc!=6){if(rightPunctuation){rightPunctuation=3;punctuationDone=true;}else leftPunctuation=3;l.Advance();skipped=true;}}
    if(bc==2){r.Expand(e,table,b&255);skipped=true;}
    else if(bc==6&&!stringSort){if(punctuationDone){r.Advance();skipped=true;}else if(ac!=6){if(leftPunctuation){leftPunctuation=1;punctuationDone=true;}else rightPunctuation=1;r.Advance();skipped=true;}else{if(leftPunctuation)leftPunctuation=1;else if(rightPunctuation)rightPunctuation=3;else leftPunctuation=GeneralOrder(a&255,b&255);l.Advance();r.Advance();punctuationDone=true;skipped=true;}}
    if(skipped)continue;
    return GeneralOrder(a&65535,b&65535);
   }
   if((pending&3)&&((a>>16)&255)!=((b>>16)&255)){accent=GeneralOrder((a>>16)&255,(b>>16)&255);pending&=~1u;}
   if((pending&4)&&(((a^b)>>24)&63)){lettercase=GeneralOrder((a>>24)&63,(b>>24)&63);pending&=~4u;}
  }
  l.Advance();r.Advance();
  while(extraLeft--)l.Advance();
  while(extraRight--)r.Advance();
 }
 if(l.Has(e)||r.Has(e)){bool rightRemains=r.Has(e);auto&tail=rightRemains?r:l;unsigned result=rightRemains?1:3;
  while(tail.Has(e)){unsigned cls=(e.Weight(table,tail.Byte(e))>>8)&255;if(cls&&!(ignoreSymbols&&cls>=6&&cls<=11))return result;tail.Advance();}
 }
 if(accent)return accent;if(lettercase)return lettercase;if(leftPunctuation)return leftPunctuation;if(rightPunctuation)return rightPunctuation;return 2;
}
// Native memory/read-budget failure is a provider boundary, not an original
// collation branch. Has stops counted scans; no partial result is published.
template<class E> unsigned General(E&e,unsigned table,unsigned flags,unsigned left,unsigned leftCount,unsigned right,unsigned rightCount){unsigned result=GeneralRun(e,table,flags,left,leftCount,right,rightCount);return e.Aborted()?0:result;}

}
