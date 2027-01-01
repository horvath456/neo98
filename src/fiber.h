// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// NEO98 owns cooperative host execution contexts. The host supplies the scheduler.
// This preserves a native Windows-service call stack while an API waits for input.
class Fiber
{
  public:
    using Entry = void (*)(void *);
    Fiber() = default;
    ~Fiber();
    Fiber(const Fiber &) = delete;
    Fiber &operator=(const Fiber &) = delete;
    // Window procedures stand in each other on this stack
    // (Application::EnterCallback). The system gives the pages as they are
    // touched. The frames of AddressSanitizer are several times larger.
#if defined(__SANITIZE_ADDRESS__)
#define NEO98_FIBER_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NEO98_FIBER_ASAN 1
#endif
#endif
#ifdef NEO98_FIBER_ASAN
    static constexpr unsigned DefaultStack = 16 * 1024 * 1024;
#elif defined(_WIN32)
    // Exception dispatch on Windows ARM64 spends far more stack than a Unix
    // signal frame, and a guest fault is delivered on the fiber that faulted.
    static constexpr unsigned DefaultStack = 16 * 1024 * 1024;
#else
    static constexpr unsigned DefaultStack = 4 * 1024 * 1024;
#endif
    bool Start(Entry, void *, unsigned stack_bytes = DefaultStack);
    void Resume();
    void Yield();
    bool Finished() const
    {
        return finished;
    }
    bool Active() const
    {
        return active;
    }
    void Run();
    // The stack, for a saved state: it is not part of one (src/x86_state.h).
    const unsigned char *StackBase() const
    {
        return stack;
    }
    unsigned StackBytes() const
    {
        return size;
    }
    // A fiber made in the place of one that had run to its end (a loaded
    // state): it is never resumed.
    void Retire()
    {
        finished = true;
    }
    // Where a fiber that has yielded stands on its own stack: its frame
    // pointer and the address it goes on at. For the one who wants to know
    // which host functions a waiting thread is inside (MachineState::Chains).
    void SavedFrame(unsigned long long &frame, unsigned long long &address) const
    {
        frame = callee.words[10];
        address = callee.words[11];
    }
    // Whether the entry has begun to run.
    bool Started() const
    {
        return started;
    }

  private:
    struct alignas(16) Context
    {
        unsigned long long words[24] = {};
#if defined(_WIN32) && defined(__x86_64__)
        // Microsoft x64 ABI treats xmm6-xmm15 as callee-saved.
        unsigned long long xmm[20] = {};
#endif
    } caller, callee;
    Entry entry = nullptr;
    void *argument = nullptr;
    unsigned char *stack = nullptr;
    unsigned size = 0;
    bool finished = false, active = false, started = false;
    void *caller_fake = nullptr, *callee_fake = nullptr;
    const void *caller_bottom = nullptr;
    __SIZE_TYPE__ caller_size = 0;
#ifdef _WIN32
    // Windows rejects a restored context whose stack pointer is outside the
    // TEB stack. A fiber runs on its own stack, so the limits move with it.
    void *caller_stack_base = nullptr, *caller_stack_limit = nullptr, *caller_deallocation = nullptr;
#endif
};
