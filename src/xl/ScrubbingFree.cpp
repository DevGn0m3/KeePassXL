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
 *
 * Windows has no such precedence. There, the entries for free() and realloc() in
 * Qt6Core.dll's own import table are pointed to versions that wipe first. Only
 * this process's copy of the table changes.
 */

#include "ScrubbingFree.h"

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

#if defined(_WIN32) && !defined(__SANITIZE_ADDRESS__)
// clang-format off
#undef NOMINMAX
#define NOMINMAX
#include <windows.h>
#include <malloc.h>
// clang-format on
#include <cstring>

namespace
{
    using FreeFunction = void(__cdecl*)(void*);
    using ReallocFunction = void*(__cdecl*)(void*, size_t);

    FreeFunction s_free = nullptr;
    ReallocFunction s_realloc = nullptr;

    void __cdecl scrubbingFree(void* ptr)
    {
        if (ptr) {
            SecureZeroMemory(ptr, _msize(ptr));
            s_free(ptr);
        }
    }

    void* __cdecl scrubbingRealloc(void* ptr, size_t size)
    {
        if (!ptr || size == 0) {
            if (ptr) {
                SecureZeroMemory(ptr, _msize(ptr));
            }
            return s_realloc(ptr, size);
        }
        const size_t available = _msize(ptr);
        void* moved = s_realloc(nullptr, size);
        if (!moved) {
            return nullptr;
        }
        memcpy(moved, ptr, size < available ? size : available);
        scrubbingFree(ptr);
        return moved;
    }

    bool replaceImport(HMODULE module, const char* function, void* replacement, void** original)
    {
        auto* base = reinterpret_cast<unsigned char*>(module);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        const auto& directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!directory.VirtualAddress) {
            return false;
        }
        for (auto* library = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
             library->Name;
             ++library) {
            if (!library->OriginalFirstThunk) {
                continue;
            }
            auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + library->OriginalFirstThunk);
            auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA*>(base + library->FirstThunk);
            for (; names->u1.AddressOfData; ++names, ++addresses) {
                if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                    continue;
                }
                const auto* import = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                if (strcmp(import->Name, function) != 0) {
                    continue;
                }
                DWORD protection = 0;
                if (!VirtualProtect(addresses, sizeof(*addresses), PAGE_READWRITE, &protection)) {
                    return false;
                }
                *original = reinterpret_cast<void*>(addresses->u1.Function);
                InterlockedExchangePointer(reinterpret_cast<void**>(&addresses->u1.Function), replacement);
                VirtualProtect(addresses, sizeof(*addresses), protection, &protection);
                return true;
            }
        }
        return false;
    }
} // namespace

bool installScrubbingFree()
{
    static const bool installed = [] {
        auto* qt = GetModuleHandleW(L"Qt6Core.dll");
        if (!qt) {
            qt = GetModuleHandleW(L"Qt6Cored.dll");
        }
        return qt
               && replaceImport(
                   qt, "free", reinterpret_cast<void*>(&scrubbingFree), reinterpret_cast<void**>(&s_free))
               && replaceImport(qt,
                                "realloc",
                                reinterpret_cast<void*>(&scrubbingRealloc),
                                reinterpret_cast<void**>(&s_realloc));
    }();
    return installed;
}
#else
bool installScrubbingFree()
{
#ifdef KPXL_NO_SCRUBBING_FREE
    return false;
#else
    return true; // free() and realloc() are already replaced
#endif
}
#endif
