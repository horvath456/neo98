// SPDX-License-Identifier: GPL-2.0-or-later
// The threads of .NET 2.0: collections of garbage while other threads
// allocate, spin without a call and sleep, Thread.Abort of a spinning thread,
// the thread pool, and faults of the processor as exceptions. Compiled and run
// in the guest by tools/test_dotnet_host.py.
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

class Threads
{
    static volatile bool stop;
    static long[] turns = new long[7];
    static object[] keep = new object[32];
    static int damaged;
    static StreamWriter log;
    static object gate = new object();

    static void Say(string s) { lock (gate) { log.WriteLine(s); log.Flush(); } }

    static void Allocate(object o)
    {
        int n = (int)o;
        Random random = new Random(n);
        while (!stop)
        {
            byte[] fresh = new byte[random.Next(16, 4000)];
            fresh[0] = fresh[fresh.Length - 1] = (byte)n;
            keep[n * 8 + random.Next(8)] = fresh;
            byte[] old = (byte[])keep[n * 8 + random.Next(8)];
            if (old != null && (old[0] != n || old[old.Length - 1] != n)) Interlocked.Increment(ref damaged);
            ++turns[n];
        }
    }

    // Without a call or an allocation the collector can stop it only through its registers.
    static void Spin(object o)
    {
        long k = 0;
        turns[(int)o] = 1;
        while (!stop) ++k;
        turns[(int)o] = k;
    }

    static bool AllRan()
    {
        foreach (long n in turns) if (n == 0) return false;
        return true;
    }

    static void Sleep(object o) { while (!stop) { Thread.Sleep(5); ++turns[(int)o]; } }

    static void Aborted()
    {
        try { for (int x = 0; ; ) x = x * 3 + 1; }
        catch (ThreadAbortException) { Thread.ResetAbort(); Say("abort: caught"); }
        finally { Say("abort: finally"); }
    }

    static int Main()
    {
        log = new StreamWriter("C:\\THREADS.TXT");
        Say("runtime " + Environment.Version.ToString(2));
        Thread[] workers = new Thread[7];
        for (int i = 0; i < 7; ++i)
        {
            workers[i] = new Thread(i < 4 ? new ParameterizedThreadStart(Allocate)
                                          : i < 6 ? new ParameterizedThreadStart(Spin) : new ParameterizedThreadStart(Sleep));
            workers[i].Start(i);
        }
        // The first run of each thread is compiled, and translated on a Mac.
        for (int i = 0; i < 2000 && !AllRan(); ++i) Thread.Sleep(10);
        for (int i = 0; i < 200; ++i) GC.Collect();
        Say("collected " + (GC.CollectionCount(2) >= 200));
        stop = true;
        bool ended = true, ran = true;
        foreach (Thread x in workers) ended &= x.Join(20000);
        foreach (long n in turns) ran &= n > 0;
        Say("ended " + ended + ", ran " + ran + ", damaged " + damaged);

        Thread aborted = new Thread(Aborted);
        aborted.Start();
        Thread.Sleep(200);
        aborted.Abort();
        Say("abort: joined " + aborted.Join(20000));

        int done = 0;
        ManualResetEvent all = new ManualResetEvent(false);
        for (int i = 0; i < 50; ++i)
            ThreadPool.QueueUserWorkItem(delegate
            {
                byte[] block = new byte[100000];
                if (Interlocked.Increment(ref done) == 50) all.Set();
            });
        Say("pool " + all.WaitOne(20000, false) + " " + done);

        try { object o = null; o.ToString(); } catch (NullReferenceException) { Say("null reference"); }
        try { int zero = 0; Say((1 / zero).ToString()); } catch (DivideByZeroException) { Say("divide by zero"); }
        Say("end");
        return damaged;
    }
}
