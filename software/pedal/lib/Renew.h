// For effects with other people's DSP classes inside.
//
//   Renew(x)     puts x back as it was at power-on, zeroed and constructed. For an effect's Init(): many classes only set
//                some of their state in their own Init(), and count on a fresh object for the rest.
//   Storage<N>   N bytes of the effect to keep such an object in, when its headers had better stay out of the effect's
//                own (they define macros, or take long to compile). The .cpp says what's in it:
//
//                    Storage<1024> state_;                            // In the class
//                    State &s = state_.Renew<State>();                // In Init()
//                    State &s = state_.As<State>();                   // Everywhere else
#pragma once

#include <cstddef>
#include <cstring>
#include <new>

template <typename T, typename... Args>
T &Renew(T &object, Args... args)
{
    memset((void *) &object, 0, sizeof(T));
    // Without this GCC drops the memset: to C++, an object's memory holds nothing until its constructor has run
    asm volatile("" : : "r"(&object) : "memory");
    return *new ((void *) &object) T(args...);
}

template <size_t N>
class Storage {
public:
    template <typename T>
    T &As()
    {
        static_assert(sizeof(T) <= N && alignof(T) <= 32, "Storage is too small");
        return *(T *) bytes_;
    }
    template <typename T>
    T &Renew() { return ::Renew(As<T>()); }

private:
    alignas(32) unsigned char bytes_[N];
};
