/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The font queries of a memory DC (tools/test_font_query_guest.py), checked
   against what Windows 98 SE answers (measured under QEMU on 29 November
   2026, and Windows 95 OSR2 the same): a new DC has the font "System"; GetTextFaceA
   with one byte writes the terminator alone; GetCharWidthA without a buffer
   answers TRUE; EnumFontsA and EnumFontFamiliesA without a name give one
   font for each installed face, the raster ones first in the order of
   their files, each with a LOGFONT whose CreateFontIndirect realizes that
   face again. Exits with the code of the first failed check. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U);API U GetLastError(void);API void SetLastError(U);
API U CreateCompatibleDC(U);API U DeleteDC(U);API U SelectObject(U,U);API U GetStockObject(U);API U SaveDC(U);API U RestoreDC(U,int);API U CreateFontIndirectA(const void*);API U DeleteObject(U);
API U GetTextFaceA(U,U,char*);API U GetCharWidthA(U,U,U,void*);API U GetTextFaceW(U,U,void*);API U GetTextMetricsA(U,void*);API U GetTextMetricsW(U,void*);
API U EnumFontsA(U,const char*,void*,U);API U EnumFontFamiliesA(U,const char*,void*,U);API U EnumFontFamiliesExA(U,const void*,void*,U,U);API U EnumFontsW(U,void*,void*,U);API U EnumFontFamiliesW(U,void*,void*,U);API U EnumFontFamiliesExW(U,void*,void*,U,U);
static U dc,seen,stop,nested,inside;static void check(int ok,U code){if(!ok)ExitProcess(code);}static int equal(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}static U word(const unsigned char*p){return p[0]|(U)p[1]<<8|(U)p[2]<<16|(U)p[3]<<24;}
/* The faces of the first callbacks of EnumFontsA, the raster fonts of the
   drive in the order Windows 98 SE gives them; then TrueType faces. */
static const char*const raster[]={"System","Fixedsys","Terminal","MS Serif","MS Sans Serif","Courier","Symbol","Small Fonts"};
static U raster_seen,vector_seen,truetype_seen,arial,courier_new,times,wingdings,ordered;
static char faces[64][32];
static U __stdcall inner(const unsigned char*lf,const unsigned char*tm,U type,U param){check(equal((const char*)lf+28,"Fixedsys")&&type==1&&param==0x12345678&&word(tm)>0,11120);++nested;return 42;}
static U __stdcall callback(const unsigned char*lf,const unsigned char*tm,U type,U param){
 /* RASTER_FONTTYPE 1, a vector font 0 (Modern of Windows 95) or
    TRUETYPE_FONTTYPE 4, in that order; the TEXTMETRIC 188 bytes behind the
    LOGFONT, its character set the LOGFONT's. */
 check((type==0||type==1||type==4)&&param==0xabcdef01&&((U)tm-(U)lf)==188,11121);check(word(tm)>0,11123);
 check(lf[23]==tm[52],11124);
 if(type==1){check(!truetype_seen&&!vector_seen,11122);if(ordered&&raster_seen<8)check(equal((const char*)lf+28,raster[raster_seen]),11125);++raster_seen;}
 else if(type==0){check(!truetype_seen,11143);++vector_seen;}
 else ++truetype_seen;
 if(seen<64){U i=0;for(;i<31&&lf[28+i];++i)faces[seen][i]=lf[28+i];faces[seen][i]=0;}
 if(equal((const char*)lf+28,"Arial"))++arial;if(equal((const char*)lf+28,"Courier New"))++courier_new;
 if(equal((const char*)lf+28,"Times New Roman"))++times;if(equal((const char*)lf+28,"Wingdings"))++wingdings;
 unsigned char local[60];for(U i=0;i<60;++i)local[i]=lf[i];for(U i=4;i<16;++i)local[i]=0;
 U f=CreateFontIndirectA(local);check(f,11126);U old=SelectObject(dc,f);char face[32];check(old&&GetTextFaceA(dc,32,face)&&equal(face,(const char*)lf+28),11127);unsigned char actual[56];check(GetTextMetricsA(dc,actual)&&word(actual),11128);check(SelectObject(dc,old)==f&&DeleteObject(f),11129);
 /* In the first callback an enumeration of its own, which answers what its
    callback answered and leaves this one's LOGFONT as it was. */
 if(!inside&&!seen){unsigned char kept[60];for(U i=0;i<60;++i)kept[i]=lf[i];inside=1;check(EnumFontsA(dc,"Fixedsys",(void*)inner,0x12345678)==42,11130);inside=0;for(U i=0;i<60;++i)check(kept[i]==lf[i],11131);}
 ++seen;return stop?0:0x80000007;
}
static void reset(void){seen=nested=raster_seen=vector_seen=truetype_seen=arial=courier_new=times=wingdings=0;}
void run_font_query_test(void){
 /* A new DC selects the system font: "System", six characters. */
 dc=CreateCompatibleDC(0);check(dc,11100);char face[40];for(U i=0;i<40;++i)face[i]='!';check(GetTextFaceA(dc,32,face)==6&&equal(face,"System")&&face[7]=='!',11101);
 /* No room writes nothing; one byte the terminator alone; four bytes "Sys". */
 for(U i=0;i<40;++i)face[i]='!';check(!GetTextFaceA(dc,0,face)&&face[0]=='!',11102);check(!GetTextFaceA(dc,1,face)&&face[0]==0&&face[1]=='!',11139);
 for(U i=0;i<40;++i)face[i]='a';check(GetTextFaceA(dc,4,face)==3&&equal(face,"Sys")&&face[4]=='a',11103);check(!GetTextFaceA(dc,0,0),11104);
 /* The widths of A, B and C in the system font, 8, 10 and 9 pixels. */
 U widths[4]={0,0,0,0x12345678};check(GetCharWidthA(dc,'A','C',widths)&&widths[0]==8&&widths[1]==10&&widths[2]==9&&widths[3]==0x12345678,11135);U one=0;check(GetCharWidthA(dc,0x10041,0x10041,&one)&&one==widths[0],11136);
 U failed[3]={0x12348001,0x5678ffff,0xabcdef01};check(!GetCharWidthA(0,0,1,failed)&&failed[0]==0xffff8001&&failed[1]==0x1234&&failed[2]==0xabcdef01,11137);check(GetCharWidthA(dc,0,0,0)==1,11138);
 /* SYSTEM_FIXED_FONT is Fixedsys; RestoreDC gives the system font back. */
 U saved=SaveDC(dc);check(saved&&SelectObject(dc,GetStockObject(16)),11105);check(GetTextFaceA(dc,32,face)==8&&equal(face,"Fixedsys"),11106);check(RestoreDC(dc,-1)&&GetTextFaceA(dc,0x10020,face)==6&&equal(face,"System"),11107);
 /* A request for Arial realizes Arial, a TrueType face of every drive. */
 unsigned char lf[60]={0};const char*requested="Arial";for(U i=0;requested[i];++i)lf[28+i]=requested[i];U mapped=CreateFontIndirectA(lf),old=SelectObject(dc,mapped);check(mapped&&old&&GetTextFaceA(dc,32,face)==5&&equal(face,"Arial"),11108);check(SelectObject(dc,old)==mapped&&DeleteObject(mapped),11109);
 /* Every installed face once: the eight raster faces first, then the
    TrueType ones, Arial, Courier New, Times New Roman and Wingdings among
    them; the callback's answer comes back. */
 ordered=1;reset();check(EnumFontsA(dc,0,(void*)callback,0xabcdef01)==0x80000007&&nested==1&&raster_seen==8&&truetype_seen>=4,11110);
 check(arial==1&&courier_new==1&&times==1&&wingdings==1,11140);
 U fonts=seen;
 /* EnumFontFamiliesA without a name gives the same faces in the same order. */
 static char first[64][32];for(U i=0;i<fonts&&i<64;++i)for(U j=0;j<32;++j)first[i][j]=faces[i][j];
 reset();check(EnumFontFamiliesA(dc,0,(void*)callback,0xabcdef01)==0x80000007&&seen==fonts&&nested==1,11141);
 for(U i=0;i<fonts&&i<64;++i)check(equal(first[i],faces[i]),11142);
 /* MS Sans Serif, a raster face, in each of its six sizes. */
 ordered=0;reset();check(EnumFontFamiliesA(dc,"MS Sans Serif",(void*)callback,0xabcdef01)==0x80000007&&seen==6&&nested==1,11111);
 /* DEFAULT_CHARSET: every face, a TrueType one of Windows 98 once for each
    of its character sets (74 for 21 faces there; 15 for 15 in Windows 95). */
 for(U i=0;i<60;++i)lf[i]=0;lf[23]=1;ordered=1;reset();check(EnumFontFamiliesExA(dc,lf,(void*)callback,0xabcdef01,0xffffffff)==0x80000007&&seen>=fonts&&nested==1,11112);
 ordered=0;lf[23]=77;seen=0;check(EnumFontFamiliesExA(dc,lf,(void*)callback,0xabcdef01,0)==1&&!seen,11113);check(EnumFontsA(dc,"Uninstalled font",(void*)callback,0xabcdef01)==1&&!seen,11114);
 /* A callback that answers 0 stops the enumeration after itself. */
 stop=1;reset();check(!EnumFontsA(dc,0,(void*)callback,0xabcdef01)&&seen==1&&nested==1,11115);stop=0;
 /* The wide forms are the error stubs of Windows 98. */
 SetLastError(99);check(!GetTextFaceW(1,32,(void*)1)&&GetLastError()==120,11116);SetLastError(99);check(!GetTextMetricsW(1,(void*)1)&&GetLastError()==120,11117);SetLastError(99);check(!EnumFontsW(1,(void*)1,(void*)1,1)&&GetLastError()==120,11118);SetLastError(99);check(!EnumFontFamiliesW(1,(void*)1,(void*)1,1)&&GetLastError()==120,11119);SetLastError(99);check(!EnumFontFamiliesExW(1,(void*)1,(void*)1,1,1)&&GetLastError()==120,11132);
 check(DeleteDC(dc),11133);check(!EnumFontsA(dc,0,(void*)callback,0)&&!GetTextFaceA(dc,32,face),11134);
}
#ifdef FONT_QUERY_STANDALONE
void mainCRTStartup(void){run_font_query_test();ExitProcess(0);}
#endif
