/*
 *  Copyright (C) 2026 KeePassXL Team
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/**
 * Upstream wipes memory released with C++ delete (core/Alloc.cpp). Qt, however,
 * allocates the contents of QString and QByteArray with malloc() and releases
 * them with free(), which leaves every temporary copy of a password or key in
 * the heap. On Linux, symbols defined by the executable take precedence over
 * the C library's, so defining free() and realloc() here covers Qt as well.
 *
 * The real free() is looked up with RTLD_NEXT to respect preloaded allocators.
 */

#include <cstddef>

#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__) && !defined(KPXL_NO_SCRUBBING_FREE)
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer)
#define KPXL_NO_SCRUBBING_FREE
#endif
#endif
#else
#define KPXL_NO_SCRUBBING_FREE
#endif

#ifndef KPXL_NO_SCRUBBING_FREE
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <malloc.h>

namespace
{
    using FreeFunction = void (*)(void*);

    std::atomic<FreeFunction> s_realFree{nullptr};
    thread_local bool t_resolving = false;

    FreeFunction realFree()
    {
        auto function = s_realFree.load(std::memory_order_acquire);
        if (!function && !t_resolving) {
            // dlsym() itself may call free()
            t_resolving = true;
            function = reinterpret_cast<FreeFunction>(dlsym(RTLD_NEXT, "free"));
            t_resolving = false;
            s_realFree.store(function, std::memory_order_release);
        }
        return function;
    }

    // The barrier stops the compiler from dropping a write to memory about to be freed
    void wipe(void* ptr, size_t size)
    {
        memset(ptr, 0, size);
        __asm__ __volatile__("" : : "r"(ptr) : "memory");
    }
} // namespace

extern "C" __attribute__((visibility("default"))) void free(void* ptr) noexcept
{
    if (!ptr) {
        return;
    }
    const int savedErrno = errno;
    wipe(ptr, malloc_usable_size(ptr));
    // Without the real function, leaking a wiped block is the only safe option
    if (auto function = realFree()) {
        function(ptr);
    }
    errno = savedErrno;
}

// The C library's realloc() may move a block without going through free()
extern "C" __attribute__((visibility("default"))) void* realloc(void* ptr, size_t size) noexcept
{
    if (!ptr) {
        return malloc(size);
    }
    if (size == 0) {
        free(ptr);
        return nullptr;
    }
    const size_t available = malloc_usable_size(ptr);
    if (size <= available && size >= available / 2) {
        return ptr;
    }
    void* moved = malloc(size);
    if (!moved) {
        return nullptr;
    }
    memcpy(moved, ptr, size < available ? size : available);
    free(ptr);
    return moved;
}
#endif
