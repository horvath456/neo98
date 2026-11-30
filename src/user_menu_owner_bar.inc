// SPDX-License-Identifier: GPL-2.0-or-later
// Owner-draw callbacks run on the window thread. Render only copies completed
// pixels, as it does for popup menus; a callback may yield or destroy its menu.
// The bar is drawn into pixels of its own, which the frame then copies
// (PaintOwnerBarItem). USER sends WM_DRAWITEM for the items of a menu bar
// only when it draws the bar: DefWindowProc of WM_NCPAINT and WM_NCACTIVATE,
// and an item the menu selects or HiliteMenuItem changes (measured in
// Windows 98 SE and 95 OSR2, tools/owner_bar_fixture.c). A window whose thread
// paints its frame (ThreadFrame) draws its bar in that frame paint
// (ServeFrameOwnerBar); for any other window the composition paints the
// frame, and the bar is drawn again when what it shows changed
// (OwnerBarSignature), at the thread's next message read. The pixels were
// drawn again whenever anything on the screen had changed, on nearly every
// message read of such a program.
struct OwnerBarView {
    HWND window=0;HMENU menu=0;unsigned signature=0;
    // Whether the bar was drawn as the bar of an active window, -1 not yet.
    int drawn_active=-1;
    Gdi::RECT rect{};unsigned char *pixels=nullptr;bool painting=false;
};
OwnerBarView owner_bars[MaxWindows];
void ReleaseOwnerBar(HWND h)
{
    const unsigned slot=(h&1023)-1;
    if(slot>=MaxWindows||owner_bars[slot].window!=h)return;
    delete[] owner_bars[slot].pixels;owner_bars[slot]={};
}
// What an owner-drawn bar shows: the menu, its place and its items, active
// or not, the colours and the menu font.
unsigned OwnerBarSignature(HWND h,const Window &w,const Win98Menu::Menu &m)
{
    unsigned hash=2166136261u;
    auto mix=[&](unsigned value){for(unsigned i=0;i<4;++i){hash^=(value>>(i*8))&255;hash*=16777619u;}};
    auto rect=[&](const Gdi::RECT &r){mix(unsigned(r.left));mix(unsigned(r.top));mix(unsigned(r.right));mix(unsigned(r.bottom));};
    mix(w.menu);rect(w.menu_bar);mix(w.menu_items);mix(CaptionActive(h,w));
    for(unsigned i=0;i<m.count&&i<w.menu_items;++i){
        mix(m.items[i].state);mix(m.items[i].type);mix(m.items[i].bitmap);mix(m.items[i].data);mix(m.items[i].id);
        rect(w.menu_item[i]);
    }
    const unsigned *colors=Win98Frame::SystemColors();
    for(unsigned i=0;i<Win98Frame::ColorCount;++i)mix(colors[i]);
    mix(MetricFont(0x501));
    return hash|1;
}
bool OwnerBarItem(const MenuItem &item){return (item.type&0x100)||item.bitmap==0xffff;}
// frame: asked by the frame paint of the window's thread, which draws the
// bar now whatever it drew before.
bool OwnerBarDue(unsigned slot,bool frame=false)
{
    const auto &w=windows[slot];const auto &v=owner_bars[slot];
    if(!w.used||!w.ready||!w.redraw||v.painting)return false;
    if((active_thread&&w.thread!=active_thread)||(active_process&&w.process!=active_process))return false;
    const HWND h=Handle(slot);
    if(ThreadFrame(h,w)&&!frame)return false;
    const auto *m=FindMenu(w.menu);if(!m)return false;
    if(!frame&&v.window==h&&v.menu==w.menu&&v.signature==OwnerBarSignature(h,w,*m))return false;
    for(unsigned i=0;i<m->count;++i)if(OwnerBarItem(m->items[i]))
        return IsVisible(h)&&!Locked(h);
    return false;
}
bool PendingOwnerBars()
{
    for(unsigned i=0;i<window_top;++i)if(TaskSlot(i)&&OwnerBarDue(i))return true;
    return false;
}
static bool Meets(const Gdi::RECT &a,const Gdi::RECT &b)
{
    return a.left<b.right&&b.left<a.right&&a.top<b.bottom&&b.top<a.bottom;
}
// Draws the owner-drawn items of the bar of slot that meet part (window
// coordinates); into the bar's pixels when they are those of this bar,
// else all items into new ones.
unsigned DrawOwnerBar(unsigned slot,const Gdi::RECT &part,bool active)
{
    const HWND h=Handle(slot);
    auto *w=Find(h);const auto rect=w->menu_bar;const HMENU handle=w->menu;
    const int width=rect.right-rect.left,height=rect.bottom-rect.top;
    auto &v=owner_bars[slot];
    if(width<=0||height<=0||width>int(settings.metrics[0])||height>int(settings.metrics[1]))return 0;
    const bool same=v.window==h&&v.menu==handle&&v.pixels&&v.rect.left==rect.left&&v.rect.top==rect.top&&
                    v.rect.right==rect.right&&v.rect.bottom==rect.bottom;
    const bool whole=!same||(part.left<=rect.left&&part.top<=rect.top&&part.right>=rect.right&&part.bottom>=rect.bottom);
    unsigned char *pixels=whole?new unsigned char[size_t(width)*height*4]{}:v.pixels;
    const auto dc=pixels?Gdi::CreateSurfaceDC({pixels,width,height,width*4,32}):0;
    if(!dc){if(whole)delete[] pixels;return 0;}
    // The pixels being drawn stay the bar's until the callbacks are done.
    if(!whole)v.pixels=nullptr;
    v.window=h;v.painting=true;
    Gdi::SetViewportOrgEx(dc,-rect.left,-rect.top);
    Gdi::SelectObject(dc,MetricFont(0x501));
    if(whole)Fill(dc,rect,Win98Frame::SystemColors()[Win98MenuDraw::ColorMenu]);
    MenuOwnerEnvironment environment;
    unsigned drawn=0;
    for(unsigned i=0;;++i){
        w=Find(h);auto *m=FindMenu(handle);
        if(!w||w->menu!=handle||!m||i>=m->count||i>=w->menu_items)break;
        auto item=m->items[i];if(!OwnerBarItem(item))continue;
        const auto box=w->menu_item[i];
        if(!whole&&!Meets(box,part))continue;
        if(!whole)Fill(dc,box,Win98Frame::SystemColors()[Win98MenuDraw::ColorMenu]);
        item.x=box.left;item.y=box.top;item.width=box.right-box.left;item.height=box.bottom-box.top;
        OwnerItemColors(dc,item.state,false);   // the bar keeps the menu colours
        if(item.type&0x100)OD::DrawOwnerItem(environment,m,handle,item,false,0,1,h,dc);
        else{
            const int saved=Gdi::SaveDC(dc);
            Gdi::SetViewportOrgEx(dc,0,0);
            item.x=box.left-rect.left+3;
            OD::DrawOwnerItem(environment,m,handle,item,true,0,1,h,dc);
            if(saved)Gdi::RestoreDC(dc,saved);
        }
        ++drawn;
    }
    Gdi::DeleteDC(dc);w=Find(h);
    unsigned painted=0;
    if(v.window==h){
        v.painting=false;
        const auto *m=w?FindMenu(handle):nullptr;
        if(w&&m&&w->menu==handle&&w->menu_bar.left==rect.left&&w->menu_bar.top==rect.top&&
           w->menu_bar.right==rect.right&&w->menu_bar.bottom==rect.bottom){
            if(whole)delete[] v.pixels;
            v.pixels=pixels;pixels=nullptr;
            v.rect=rect;v.menu=handle;v.signature=OwnerBarSignature(h,*w,*m);v.drawn_active=active;
            w->native_invalid=true;painted=drawn?drawn:1;
        }
    }
    if(pixels&&(whole||v.pixels!=pixels))delete[] pixels;
    return painted;
}
unsigned ServeOwnerBars(HWND only)
{
    // One window: its slot alone; all: the bound task's windows in the
    // order of the slots.
    // window_top is read again for each slot: a callback may create windows.
    const unsigned first=only?(only&1023)-1:0;
    unsigned painted=0;
    for(unsigned slot=first;slot<(only?first+1:window_top)&&slot<MaxWindows;++slot){
        if(!TaskSlot(slot))continue;
        const HWND h=Handle(slot);if((only&&h!=only)||!OwnerBarDue(slot))continue;
        const auto *w=Find(h);
        if(DrawOwnerBar(slot,w->menu_bar,CaptionActive(h,*w)))++painted;
    }
    return painted;
}
// The frame paint of a window whose thread paints its frame, for part of
// it (window coordinates): the owner-drawn items of the bar in it get
// WM_DRAWITEM now, in that thread, before the frame copies them.
// activation: the frame paint of WM_NCACTIVATE (0 or 1), which draws the
// bar only when it was drawn for the other state: Windows 98 SE draws it at
// the WM_NCACTIVATE of an activation alone, not when the WM_NCPAINT of the
// window coming to the top drew it just before (Notepad with its bar drawn
// by its owner, tools/owner_bar_fixture.c). That WM_NCPAINT draws it as the
// bar of an active window, since the window is the active one of its queue
// already; -1 for any other paint.
unsigned ServeFrameOwnerBar(HWND h,const Gdi::RECT &part,int activation)
{
    const unsigned slot=(h&1023)-1;
    if(slot>=MaxWindows||Handle(slot)!=h||!OwnerBarDue(slot,true))return 0;
    const auto *w=Find(h);
    if(!w||!(w->nonclient_flags&1)||!Meets(w->menu_bar,part))return 0;
    const auto &v=owner_bars[slot];
    const bool active=activation>=0?activation!=0:CaptionActive(h,*w)||ThreadActivation(w->thread).active==h;
    if(activation>=0&&v.window==h&&v.menu==w->menu&&v.pixels&&v.drawn_active==int(active))return 0;
    return DrawOwnerBar(slot,part,active);
}
void PaintOwnerBarItem(const Window &w,Gdi::POINT p,const Gdi::RECT &box)
{
    if(&w==&desktop)return;
    const unsigned slot=unsigned(&w-windows);if(slot>=MaxWindows)return;
    const auto &v=owner_bars[slot];
    if(v.window!=Handle(slot)||v.menu!=w.menu||!v.pixels)return;
    const int width=v.rect.right-v.rect.left,height=v.rect.bottom-v.rect.top;
    Gdi::IntersectClipRect(screen,box.left,box.top,box.right,box.bottom);
    Gdi::CopySurface(screen,p.x+v.rect.left,p.y+v.rect.top,{v.pixels,width,height,width*4,32});
}
