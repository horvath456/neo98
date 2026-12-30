// SPDX-License-Identifier: GPL-2.0-or-later
#include "x86_app.h"
#include "win98_multiwait.h"
#include "win98_queue_status.h"
#include <string.h>
namespace X86 {
namespace {
// A thread of another process, named by a key of its own so the wait keys stay
// 32 bits. DuplicateHandle carries a thread across processes in Windows 98
// (KERNEL32 refuses only the two memory-context types and type 15h),
// and DirectSound waits in the client process on the mixer thread it asked
// DDHELP.EXE to create. The thread table is the one kernel table of this port
// that belongs to a process, so a waitable reference to a foreign thread needs
// the process with it; this table holds the pairs for the length of a wait.
//
constexpr unsigned ForeignThreadKind = 11;
struct ForeignThread
{
    Application *owner = nullptr;
    unsigned index = 0, uses = 0;
};
ForeignThread foreign_threads[64];
unsigned HoldForeignThread(Application *owner, unsigned index)
{
    for (auto &entry : foreign_threads)
        if (entry.uses && entry.owner == owner && entry.index == index)
        {
            ++entry.uses;
            return unsigned(&entry - foreign_threads) + 1;
        }
    for (auto &entry : foreign_threads)
        if (!entry.uses)
        {
            entry = ForeignThread{owner, index, 1};
            return unsigned(&entry - foreign_threads) + 1;
        }
    return 0;
}
bool ForeignThreadDone(unsigned slot)
{
    const auto &entry = foreign_threads[slot];
    return !entry.owner || entry.owner->ThreadDone(entry.index);
}
} // namespace
bool Application::ThreadDone(unsigned index) const { return index < ThreadCapacity && threads[index].done; }
unsigned Application::WaitQueueStatus(unsigned index,bool observe,unsigned mask){
 unsigned status=User::WaitQueueStatus(observe,mask);
 status|=SentQueueStatus(index,observe&&(mask&0x40));
 status|=HeldInputStatus(index,observe,mask);
 const auto now=Now();
 for(auto&timer:timers)if(timer.thread==index&&(!timer.hwnd||User::IsWindow(timer.hwnd))){
  bool ready=timer.pending||(timer.used&&now>=timer.deadline);
  if(ready){status|=0x100000;if(!timer.wait_observed)status|=0x10;if(observe&&(mask&0x10))timer.wait_observed=true;}
  else timer.wait_observed=false;
 }
 return status;
}
unsigned Application::QueueStatusApi(ApiName name,const unsigned*a){
 const bool input=API_IS(name,"GetInputState");
 const unsigned mask=input?Win98QueueStatus::InputMask:Win98QueueStatus::Mask(a[0]);
 // USER synchronizes input, but querying queue bits does not dispatch sent WndProcs.
 DrainInput();
 const unsigned status=WaitQueueStatus(current_thread,true,mask);
 unsigned changed=status&65535;
 return Win98QueueStatus::Query(status>>16,changed,mask,input);
}
bool Application::WaitObjectReady(unsigned key,unsigned tid){
 const unsigned kind=key>>16,object=(key&65535)-1;
 return kind==ForeignThreadKind?ForeignThreadDone(object):
  kind==1?events[object].signaled:kind==2?threads[object].done:
  kind==3?(!kernel_mutexes[object].owner||kernel_mutexes[object].owner==tid):
  kind==4?Win98Semaphore::CanAcquire(semaphores[object].data):
  kind==8?change_notifications[object].signaled:
  kind==9?ForeignProcessSignaled(object):ChildSignaled(object,kind==7);
}
bool Application::MultiwaitReady(unsigned index){
 auto&t=threads[index];auto&w=t.multiwait;
 if(w.message&&index==InputThread()&&InputPending(t.id))return true; // Drain real input before retesting its queue category.
 unsigned status=w.message?WaitQueueStatus(index):0;
 bool queue=w.message&&((status|((w.flags&4)?status>>16:0))&w.mask&65535);
 bool all=true;
 for(unsigned i=0;i<w.count;++i){
  const bool ready=WaitObjectReady(w.objects[i],t.id);
  if(ready&&!w.all)return true;if(!ready)all=false;
 }
 return (w.all?all&&(!w.message||queue):queue)||(t.deadline&&Now()>=t.deadline);
}
unsigned Application::AcquireWaitObject(unsigned key,unsigned tid){
 unsigned kind=key>>16,object=(key&65535)-1;
 if(kind==1&&!events[object].manual)events[object].signaled=false;
 if(kind==4)Win98Semaphore::Acquire(semaphores[object].data);
 if(kind==3){auto&m=kernel_mutexes[object];bool abandoned=m.abandoned;m.owner=tid;++m.recursion;m.abandoned=false;return abandoned?0x80:0;}
 return 0;
}
// ---- A signal ends the waits for its object ----
// VWIN32 does it in the call that signals (SetEvent, PulseEvent,
// ReleaseSemaphore, ReleaseMutex): it goes through the waits for the object,
// the thread of the highest priority first and among equals the one that has
// waited longest, and gives each of them what it waited for while the object
// has something to give. An event with automatic reset is used up by the
// first, a mutex belongs to it. The thread runs later and finds its answer.
//
// The threads used to look at the signal themselves when they ran again. A
// SetEvent with a ResetEvent behind it then woke nobody, and a thread that set
// an event with automatic reset and waited for it itself took it from the one
// that had waited before. The runtime of .NET stands still for both: a
// collection of its garbage stops its threads with such events.
//
// The look at the signal stays (Runnable, WaitForSingleObject, Wait below): a
// thread or a process that ends has no such call.
unsigned Application::object_wait_order;
// Would the wait of this thread end if it took the object now? The index of
// the object in the wait comes with the answer.
bool Application::WaitEndsFor(unsigned thread,unsigned key,unsigned&index){
 auto&t=threads[thread];const auto&wait=t.object_wait;
 if(!wait.kind||wait.done||!t.fiber||t.done||(t.alertable&&t.apc_count))return false;
 index=0;
 if(wait.kind==1){
  const auto*h=FindKernelHandle(wait.handle);
  return h&&((h->kind<<16)|(h->object+1))==key;
 }
 const auto&w=t.multiwait;
 while(index<w.count&&w.objects[index]!=key)++index;
 if(index==w.count)return false;
 for(unsigned i=0;i<w.count;++i){
  if(i==index)continue;
  // Another object that is ready has ended a wait for any of them already.
  if(WaitObjectReady(w.objects[i],t.id)!=w.all)return false;
 }
 if(!w.all||!w.message)return true;
 struct Binding{unsigned p=User::CurrentProcess(),t=User::CurrentThread();~Binding(){User::BindTask(p,t);}}binding;
 User::BindTask(process_id,t.id);
 const unsigned status=WaitQueueStatus(thread);
 return((status|((w.flags&4)?status>>16:0))&w.mask&65535)!=0;
}
void Application::EndObjectWait(unsigned thread,unsigned index){
 auto&t=threads[thread];auto&wait=t.object_wait;const auto&w=t.multiwait;
 unsigned abandoned=0;
 if(wait.kind==1){
  const auto*h=FindKernelHandle(wait.handle);
  abandoned=AcquireWaitObject((h->kind<<16)|(h->object+1),t.id);
 }
 else if(!w.all)abandoned=AcquireWaitObject(w.objects[index],t.id);
 else for(unsigned i=0;i<w.count;++i)abandoned|=AcquireWaitObject(w.objects[i],t.id);
 wait.result=abandoned+(w.all||wait.kind==1?0:index);wait.done=true;
}
void Application::SatisfyWaits(unsigned kind,unsigned object){
 const unsigned key=(kind<<16)|(object+1);
 for(;;){
  if(kind==1?!events[object].signaled:kind==3?kernel_mutexes[object].owner!=0:!Win98Semaphore::CanAcquire(semaphores[object].data))return;
  Application*process=nullptr;unsigned thread=0,index=0;
  for(auto*each:session_processes){
   if(!each||each->state==Failed||each->state==Exited)continue;
   for(unsigned i=0;i<ThreadCapacity;++i){
    if(!(each->object_waiters[i/32]&(1u<<(i%32))))continue;
    unsigned at=0;if(!each->WaitEndsFor(i,key,at))continue;
    const auto&t=each->threads[i];
    if(process){
     const auto&first=process->threads[thread];
     const unsigned a=t.control_priority.effective,b=first.control_priority.effective;
     if(a<b||(a==b&&int(t.object_wait.order-first.object_wait.order)>0))continue;
    }
    process=each;thread=i;index=at;
   }
  }
  if(!process)return;
  process->EndObjectWait(thread,index);
  process->WakeThread(thread);
 }
}
void Application::SignalEvent(unsigned object){events[object].signaled=true;SatisfyWaits(1,object);}
// The call that waits, around its loop. The thread may wait a second time
// inside of it: a callback of a paint that a message wait serves.
Application::ObjectWaitScope::ObjectWaitScope(Application&a):app(a),thread(a.current_thread),outer(a.threads[a.current_thread].object_wait){
 app.threads[thread].object_wait={};
}
Application::ObjectWaitScope::~ObjectWaitScope(){
 app.threads[thread].object_wait=outer;
 if(!outer.kind)app.object_waiters[thread/32]&=~(1u<<(thread%32));
}
// Nothing is ready: from here a signal may end the wait. The place in the
// queue is the one of the first time.
void Application::ObjectWaitScope::Stand(unsigned kind,unsigned handle){
 auto&wait=app.threads[thread].object_wait;
 if(wait.kind)return;
 wait.kind=kind;wait.handle=handle;wait.order=++object_wait_order;
 app.object_waiters[thread/32]|=1u<<(thread%32);
}
struct Application::MultiwaitEnvironment {
 Application&app;bool message=false;unsigned mask=0,flags=0;
 explicit MultiwaitEnvironment(Application&a):app(a){}
 void Error(unsigned e){app.last_error=e;}
 void Lock(){}void Unlock(){} // Cooperative scheduler owns the native critical section.
 void DeliverAPC(){app.DeliverApcs();}
 unsigned Resolve(unsigned handle){
  app.TickWaitableTimers();
  auto*h=app.FindKernelHandle(handle);
  // Required access 0, as WaitForMultipleObjectsEx looks handles up; a missing SYNCHRONIZE is no error on Win98.
  if(!h||h->kind==5||h->kind>=10){Error(6);return 0;}
  unsigned k=h->kind,o=h->object;
  // A thread handle that came from another process names that process's
  // thread, so the key names the pair instead of an index of this one.
  if(k==2){
   Application*owner=app.ThreadHandleOwner(h);
   if(owner!=&app){
    const unsigned slot=HoldForeignThread(owner,o);
    if(!slot){Error(8);return 0;}
    ++owner->threads[o].references;
    return(ForeignThreadKind<<16)|slot;
   }
  }
  if(k==1)++app.events[o].references;else if(k==2)++app.threads[o].references;
  else if(k==3)++app.kernel_mutexes[o].references;else if(k==4)++app.semaphores[o].references;
  else if(k==8)++app.change_notifications[o].references;
  // A foreign process handle owns no record of this session; it names a
  // process identity and needs no reference of its own.
  else if(k!=9)app.ReferenceChild(o);
  return(k<<16)|(o+1);
 }
 void Release(unsigned key){
  unsigned k=key>>16,o=(key&65535)-1;
  if(k==ForeignThreadKind){
   auto&entry=foreign_threads[o];
   if(entry.owner)--entry.owner->threads[entry.index].references;
   if(entry.uses&&!--entry.uses)entry=ForeignThread{};
   return;
  }
  if(k==1){if(!--app.events[o].references&&app.events[o].timer)app.CancelTimerApcs(o);}else if(k==2)--app.threads[o].references;
  else if(k==3){if(!--app.kernel_mutexes[o].references)app.kernel_mutexes[o]={};}
  else if(k==4){if(!--app.semaphores[o].references)app.semaphores[o]={};}
  else if(k==8){if(!--app.change_notifications[o].references)app.CloseChangeNotification(o+1);}
  else if(k!=9)app.ReleaseChild(o);
 }
 unsigned Wait(unsigned count,const unsigned*objects,unsigned timeout,unsigned all,unsigned alert){

  auto&t=app.threads[app.current_thread];auto saved=t.multiwait;
  ObjectWaitScope scope(app);
  const bool saved_alert=t.alertable;t.alertable=alert!=0;
  t.multiwait={};auto&w=t.multiwait;w.count=count;w.all=all!=0;w.message=message;w.mask=mask;w.flags=flags;
  for(unsigned i=0;i<count;++i)w.objects[i]=objects[i];
  const auto deadline=timeout==~0u?0:app.Now()+(unsigned long long)timeout*1000;
  unsigned result=~0u;
  for(;;){
   if(message)app.DrainInput();
   if(app.state==Failed||app.state==Exited)break;
   if(t.object_wait.done){result=t.object_wait.result;break;}
   if(t.alertable&&t.apc_count){result=0xc0;break;}
   unsigned status=message?app.WaitQueueStatus(app.current_thread):0;
   // A journal hook of the thread has work: it is done when the thread reads
   // its messages (src/x86_hooks.cpp), so the wait ends as for input.
   // An event USER posted into the queue for a foreground change from
   // another thread (a deactivation, an activation, the foreground leaving,
   // a press's activation) is carried out when the thread next reads its
   // messages (GetMessageA): a message wait ends for it as for input. It
   // made the thread runnable (Application::Runnable) without ending the
   // wait, and the thread ran in its wait without end.
   bool queue=message&&(((status|((flags&4)?status>>16:0))&mask&65535)||app.JournalReady(app.current_thread)||
                        User::HasQueueActivation(t.id)),ready=true;
   unsigned first=~0u;
   for(unsigned i=0;i<count;++i){
    const bool yes=app.WaitObjectReady(objects[i],t.id);
    if(!yes)ready=false;else if(first==~0u)first=i;
   }
   bool acquired=all?(ready&&(!message||queue)):(first!=~0u||queue);
   if(acquired){
    // Check every mutex before consuming anything in a wait-all transaction.
    unsigned begin=all?0:first,end=all?count:(first==~0u?0:first+1);bool overflow=false;
    for(unsigned i=begin;i<end;++i)if((objects[i]>>16)==3&&app.kernel_mutexes[(objects[i]&65535)-1].recursion==~0u)overflow=true;
    if(overflow){Error(8);break;}
    result=all?0:(first==~0u?count:first);
    for(unsigned i=begin;i<end;++i)if(app.AcquireWaitObject(objects[i],t.id)&&result<0x80)result=0x80+(all?0:i);
    break;
   }
   if(!timeout||(deadline&&app.Now()>=deadline)){result=258;break;}
   scope.Stand(2,0);t.block=7;app.ArmTimeout(timeout);t.deadline=deadline;app.Suspend(Idle);
  }
  t.multiwait=saved;t.alertable=saved_alert;t.block=0;t.deadline=0;return result;
 }
 unsigned Status(){return app.WaitQueueStatus(app.current_thread);}
 bool Allocate(unsigned count){if(!count||count>64){Error(151);return false;}return true;}
 void SetMask(unsigned value){mask=value;}void ResetQueue(){}void PrepareQueue(){}void ProcessWake(){}void Free(){}
 unsigned KernelWait(unsigned count,const unsigned*handles,unsigned timeout,unsigned all,unsigned alert){
  // USER appends a task event; native queue state supplies that object directly.
  if(!count)return Wait(0,nullptr,timeout,all,alert);
  return Win98Multiwait::Kernel(*this,count,handles,all,timeout,alert);
 }
 unsigned WaitQueue(unsigned value,unsigned timeout,unsigned){
  message=true;mask=value;return Wait(0,nullptr,timeout,0,0)==~0u?0:1;
 }
};
unsigned Application::MultiwaitApi(ApiName name,const unsigned*a){
 MultiwaitEnvironment e(*this);
 // A wait for messages needs the thread's queue (User::InitThreadInput).
 if(!strncmp(name,"Msg",3)||API_IS(name,"WaitMessage"))User::InitThreadInput(ThreadId(),process_id);
 if(API_IS(name,"WaitMessage")){
  unsigned result=Win98Multiwait::MessageOnly(e);return state==Failed||state==Exited?0:result;
 }
 const bool msg=!strncmp(name,"Msg",3),ex=strstr(name,"Ex")!=nullptr;
 unsigned count=a[0],timeout=msg?(ex?a[2]:a[3]):a[3],all=msg?(ex?a[4]&1:a[2]!=0):a[2],alert=msg?(ex?a[4]&2:0):(ex?a[4]:0);
 unsigned mask=msg?(ex?a[3]:a[4]):0,flags=msg?(ex?a[4]:all):0;
 if(msg&&(flags&~7u))return ~0u;

 unsigned handles[64]{};
 if((!msg&&!count)||count>64){last_error=151;return ~0u;}
 if(count&&(!a[1]||!virtual_memory.Access(a[1],count*4,false))){last_error=87;return ~0u;}
 if(count&&!Read(a[1],handles,count*4))return ~0u;
 if(msg){e.message=true;e.flags=flags;return Win98Multiwait::Message(e,count,handles,timeout,mask,flags);}
 return Win98Multiwait::Kernel(e,count,handles,all,timeout,alert);
}
}
