// What the files carried over from the other version of this game are built on: their names for the
// kernel's memory and log functions, and DTR_ADDR, an address on the disc and under Title Update #1.
#pragma once
#include <cstdint>

#include <cstring>

#include "core/log.h"
#include "cpu/dispatch.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dtr
{
    void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));   // host.cpp

    struct Addr
    {
        uint32_t disc, update;
        constexpr Addr(uint32_t both) : disc(both), update(both) {}
        constexpr Addr(uint32_t d, uint32_t u) : disc(d), update(u) {}
        operator uint32_t() const { return kernel::TitleUpdated() ? update : disc; }
    };
    inline uint32_t SystemAlloc(uint32_t bytes)   // zeroed memory the game can read
    {
        const uint32_t at = mem::AllocSystem(bytes);
        if (at)
            std::memset(kernel::HostPtr(at), 0, bytes);
        return at;
    }
}

#define DTR_ADDR(disc, update) dtr::Addr(disc, update)
#define PPC_LOAD_U8(a) kernel::R8(uint32_t(a))
#define PPC_LOAD_U16(a) kernel::R16(uint32_t(a))
#define PPC_LOAD_U32(a) kernel::R32(uint32_t(a))
#define PPC_STORE_U8(a, v) kernel::W8(uint32_t(a), uint8_t(v))
#define PPC_STORE_U16(a, v) kernel::W16(uint32_t(a), uint16_t(v))
#define PPC_STORE_U32(a, v) kernel::W32(uint32_t(a), uint32_t(v))
#define FUNCFIND(a) dispatch::Find(uint32_t(a))
