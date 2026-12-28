// SPDX-License-Identifier: GPL-2.0-or-later
// SHELL32's special folders. `string` is the resource of SHELL32.DLL with the
// long name, the short one follows it: "History" is "Historial" in a Spanish
// Windows. The names here are the English ones.
#pragma once
namespace Win98SpecialFolders {
struct Entry {unsigned id,root;const char *value,*long_name,*short_name;unsigned string=0;};
inline constexpr Entry Table[]={
 {0x0u,0x0u,"","",""},
 {0x12u,0x0u,"","",""},
 {0x11u,0x0u,"","",""},
 {0x1u,0x0u,"","",""},
 {0x3u,0x0u,"","",""},
 {0x4u,0x0u,"","",""},
 {0xau,0x0u,"","",""},
 {0x14u,0x80000001u,"Fonts","Fonts","Fonts",9112},
 {0x10u,0x80000001u,"Desktop","Desktop","Desktop",9092},
 {0x7u,0x80000001u,"Startup","Start Menu\\Programs\\StartUp","StrtMenu\\Programs\\Startup",9102},
 {0x2u,0x80000001u,"Programs","Start Menu\\Programs","StrtMenu\\Programs",9094},
 {0xbu,0x80000001u,"Start Menu","Start Menu","StrtMenu",9104},
 {0x8u,0x80000001u,"Recent","Recent","Recent",9096},
 {0x9u,0x80000001u,"SendTo","SendTo","SendTo",9098},
 {0x5u,0x80000001u,"Personal","My Documents","MyDocs",9100},
 {0x6u,0x80000001u,"Favorites","Favorites","Favorite",9106},
 {0x13u,0x80000001u,"NetHood","NetHood","NetHood",9108},
 {0x1bu,0x80000001u,"PrintHood","PrintHood","PrtHood",9117},
 {0x15u,0x80000001u,"Templates","ShellNew","ShellNew",9110},
 {0x18u,0x80000002u,"Common Startup","All Users\\Start Menu\\Programs\\StartUp","allusers\\StrtMenu\\Programs\\Startup",28932},
 {0x17u,0x80000002u,"Common Programs","All Users\\Start Menu\\Programs","allusers\\Programs",28930},
 {0x16u,0x80000002u,"Common Start Menu","All Users\\Start Menu","allusers\\StrtMenu",28928},
 {0x19u,0x80000002u,"Common Desktop","All Users\\Desktop","allusers\\Desktop",28934},
 {0x1fu,0x80000002u,"Common Favorites","All Users\\Favorites","allusers\\Favorite",28936},
 {0x1au,0x80000001u,"AppData","Application Data","AppData",9090},
 {0x1du,0x80000001u,"AltStartup","Start Menu\\Programs\\StartUp","StrtMenu\\Programs\\Startup",9088},
 {0x1eu,0x80000002u,"Common AltStartup","Start Menu\\Programs\\StartUp","StrtMenu\\Programs\\Startup",9088},
 {0x20u,0x80000001u,"Cache","Temporary Internet Files","Cache",9119},
 {0x21u,0x80000001u,"Cookies","Cookies","Cookies",9121},
 {0x22u,0x80000001u,"History","History","History",9123},
};
}
