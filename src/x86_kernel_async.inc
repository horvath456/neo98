// SPDX-License-Identifier: GPL-2.0-or-later
bool Application::EnqueueApc(unsigned index,unsigned procedure,const unsigned *args,unsigned count,unsigned io){
    if(index>=ThreadCapacity||threads[index].done||!threads[index].fiber){last_error=6;return false;}
    auto &t=threads[index];if(t.apc_count==64){last_error=8;return false;}
    auto &entry=t.apcs[t.apc_count++];entry.procedure=procedure;entry.count=count;entry.io=io;
    for(unsigned i=0;i<count;++i)entry.args[i]=args[i];return true;
}
bool Application::DeliverApcs(){
    auto &t=threads[current_thread];bool delivered=false;
    while(t.apc_count&&state!=Failed&&state!=Exited){
        auto item=t.apcs[0];memmove(t.apcs,t.apcs+1,(--t.apc_count)*sizeof item);
        const bool saved=t.alertable;t.alertable=false;
        Call(item.procedure,item.args,item.count);t.alertable=saved;delivered=true;
    }return delivered;
}
unsigned Application::KernelAsyncApi(ApiName name,const unsigned *a){
    TickWaitableTimers();
    switch (name.id)
    {
    API_CASE("QueueUserAPC"){
        unsigned index=current_thread;
        if(a[1]!=0xfffffffe){auto *h=FindKernelHandle(a[1]);if(!h||h->kind!=2){last_error=6;return 0;}index=h->object;}
        return EnqueueApc(index,a[0],a+2,1,0);
    }
    API_CASE("SleepEx"){
        auto &t=threads[current_thread];const bool saved=t.alertable;t.alertable=a[1]!=0;
        const auto deadline=a[0]==~0u?0:Now()+(unsigned long long)a[0]*1000;
        unsigned result=0;
        for(;;){
            if(t.alertable&&t.apc_count){DeliverApcs();result=0xc0;break;}
            if(!a[0]||(deadline&&Now()>=deadline)){if(!a[0])Suspend(Running);break;}
            t.block=3;ArmTimeout(a[0]);t.deadline=deadline;Suspend(Idle);if(state==Exited||state==Failed)break;
        }t.alertable=saved;t.block=0;t.deadline=0;return result;
    }
    API_CASE("WaitForSingleObjectEx"){
        const unsigned scratch=Allocate(4);if(!scratch){last_error=8;return ~0u;}Write32(scratch,a[0]);
        const unsigned args[]={1,scratch,0,a[1],a[2]};unsigned result=MultiwaitApi("WaitForMultipleObjectsEx",args);Free(scratch);return result;
    }
    API_CASE("FreeLibraryAndExitThread"){ModuleApi("FreeLibrary",a);return ThreadApi("ExitThread",a+1);}
    API_CASE("UninitializeCriticalSection")return CriticalApi("UninitializeCriticalSection",a);
    API_CASE("PulseEvent"){
        auto *h=FindKernelHandle(a[0]);if(!h||h->kind!=1||events[h->object].timer){last_error=6;return 0;}
        if(!(h->access&2)){last_error=5;return 0;}
        SignalEvent(h->object);events[h->object].signaled=false;return 1;
    }
    API_CASE("TerminateProcess"){
        auto *target=ProcessFromHandle(a[0]);if(!target){last_error=6;return 0;}
        if(target->state==Exited){last_error=5;return 0;}
        target->TerminateSelf(a[1]);
        return 1;
    }
    default:
        break;
    }
    unsigned index=current_thread;
    // The primary thread of a process this one created. Windows 98 reads and
    // sets the registers of any thread; a protected program is started
    // suspended and gets its first code that way (SafeDisc).
    if((API_IS(name,"GetThreadContext")||API_IS(name,"SetThreadContext")))
        if(const auto *h=a[0]!=0xfffffffe?FindKernelHandle(a[0]):nullptr;h&&h->kind==7){
            const bool store=API_IS(name,"SetThreadContext");
            bool ended=false;Application *child=ChildApplication(h->object,ended);
            if(!child||ended||child->Arm64Process()||!virtual_memory.Access(a[1],204,!store)){last_error=87;return 0;}
            const unsigned flags=Read32(a[1]);if(flags&~0x1001fu){last_error=87;return 0;}
            if(const unsigned error=child->ThreadContext(0,a[1],flags,store,this)){last_error=error;return 0;}
            return 1;
        }
    if(a[0]!=0xfffffffe){auto *h=FindKernelHandle(a[0]);if(!h||h->kind!=2){last_error=6;return 0;}index=h->object;}
    auto &t=threads[index];
    if(API_IS(name,"TerminateThread")){
        if(user_initialized){HandForegroundOn(t.id);DestroyThreadWindows(t.id);User::ForgetThreadQueue(t.id);}
        t.done=true;t.result=a[1];t.apc_count=0;User::ReleaseWindowUpdateLock(process_id,t.id);User::DropScreenThread(process_id,t.id);
        AbandonMutexes(t.id);return 1;
    }
    const bool set=API_IS(name,"SetThreadContext");
    if(!API_IS(name,"GetThreadContext")&&!set){Fail(name);return 0;}
    if(t.done||!virtual_memory.Access(a[1],204,!set)){last_error=87;return 0;}
    const unsigned flags=Read32(a[1]);if(flags&~0x1001fu){last_error=87;return 0;}
    if(const unsigned error=ThreadContext(index,a[1],flags,set)){last_error=error;return 0;}
    return 1;
}
// The registers of a thread of this process, from or to the CONTEXT at p (204
// bytes the caller has checked). Only the bits 1, 2, 4, 8 and 10h of flags
// count, as in VWIN32's services 3 and 4, which GetThreadContext and
// NDPHLPR.VXD (src/x86_ndphlpr.cpp) both end in. Answers 0 or the error.
unsigned Application::ThreadContext(unsigned index,unsigned p,unsigned flags,bool set,Application *caller){
    // The CONTEXT lies in the memory of the process that asks.
    Application &m=caller?*caller:*this;
    // Its thread stands still then, and goes on from its saved registers.
    const bool saved_registers=index!=current_thread||caller;
    auto &t=threads[index];
    // A register write to a detached context cannot load segment descriptors
    // (Unicorn's context has no MMU). Switch the live engine temporarily.
    struct ContextScope {
        Cpu *cpu;CpuContext *saved=nullptr;
        ~ContextScope(){if(saved){cpu->Restore(saved);cpu->FreeContext(saved);}}
    } scope{cpu};
    if(saved_registers){
        if(cpu->NewContext(scope.saved)!=CpuError::Ok){return 8;}
        if(cpu->Save(scope.saved)!=CpuError::Ok||cpu->Restore(t.context)!=CpuError::Ok){return 87;}
    }
    const auto reg=[&](unsigned offset,int id,unsigned bytes=4){
        unsigned char value[16]{};unsigned result,word=0;const bool wide=id>=Reg::Fp0;
        if(set){if(!m.Read(p+offset,value,bytes))return false;memcpy(&word,value,4);result=wide?cpu->SetWide(id,value):cpu->Set(id,word);}
        else{if(wide)result=cpu->GetWide(id,value);else{result=cpu->Get(id,word);memcpy(value,&word,4);}if(result==CpuError::Ok)m.Store(p+offset,value,bytes);}
        return result==CpuError::Ok;
    };
    bool ok=true;
    if(flags&1){ok=reg(180,Reg::Ebp)&&reg(184,Reg::Eip)&&reg(188,Reg::Cs)&&reg(192,Reg::Eflags)&&reg(196,Reg::Esp)&&reg(200,Reg::Ss);}
    if(ok&&(flags&2))ok=reg(156,Reg::Edi)&&reg(160,Reg::Esi)&&reg(164,Reg::Ebx)&&reg(168,Reg::Edx)&&reg(172,Reg::Ecx)&&reg(176,Reg::Eax);
    if(ok&&(flags&4))ok=reg(140,Reg::Gs)&&reg(144,Reg::Fs)&&reg(148,Reg::Es)&&reg(152,Reg::Ds);
    if(ok&&(flags&8)){
        ok=reg(28,Reg::Fpcw)&&reg(32,Reg::Fpsw)&&reg(36,Reg::Fptag)&&reg(40,Reg::Fip)&&reg(44,Reg::Fcs)&&reg(48,Reg::Fdp)&&reg(52,Reg::Fds);
        // The registers follow as FNSAVE writes them, the top of the stack
        // first; the engine names them by their places in the processor.
        unsigned status=0;ok=ok&&cpu->Get(Reg::Fpsw,status)==CpuError::Ok;
        for(unsigned i=0;ok&&i<8;++i)ok=reg(56+i*10,Reg::Fp0+((status>>11)+i&7),10);
        if(!set)m.Write32(p+136,0);
    }
    if(ok&&(flags&16)){const int ids[]={Reg::Dr0,Reg::Dr1,Reg::Dr2,Reg::Dr3,Reg::Dr6,Reg::Dr7};for(unsigned i=0;ok&&i<6;++i)ok=reg(4+i*4,ids[i]);}
    // A native API wait has no executable x86 body. Expose its caller's
    // continuation, then preserve a SetThreadContext redirection across the
    // eventual native API return instead of overwriting EIP/ESP in Dispatch.
    const bool native_wait=saved_registers && t.pending>=GateBase &&
        t.pending<GateBase+import_count*16 && !((t.pending-GateBase)&15);
    if(ok&&!set&&(flags&1)&&native_wait&&!t.context_redirect){
        unsigned sp=0;cpu->Get(Reg::Esp,sp);
        const auto &call=imports[(t.pending-GateBase)/16];
        if(virtual_memory.Access(sp,4,false)){
            m.Write32(p+184,Read32(sp));
            m.Write32(p+196,sp+4+((call.argc&0x80000000u)?0:(call.argc&0x7fffffffu)*4));
        }
    }
    if(ok&&set&&(flags&1)&&native_wait){
        t.context_redirect=flags;
        t.redirect_eip=m.Read32(p+184);t.redirect_esp=m.Read32(p+196);
        if(flags&2)t.redirect_eax=m.Read32(p+176);
    }
    // Win98's public context is the 204-byte i386 structure; extended SSE state
    // requires its separate VWIN32 contract and is not silently claimed here.
    if(ok&&set&&saved_registers)ok=cpu->Save(t.context)==CpuError::Ok;
    return ok?0:87;
}
