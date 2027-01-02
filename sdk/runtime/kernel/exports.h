#pragma once
#include <cstdlib>

#include "core/log.h"
#include "kernel/kernel.h"

// test runs: DTRX_XAM_TRACE=1 logs every call the title makes to XAM, but those it polls
namespace kernel {
inline void TraceExport(const char* name, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t result, uint32_t lr) {
    std::string n = name;
    if (n.starts_with("XamInput") || n == "XNotifyGetNext" || n.starts_with("NetDll") || n == "XamAlloc" || n == "XamFree") return;
    LOGR("xam: %s(%X, %X, %X, %X) = %X from %08X", name, a, b, c, d, result, lr);
}
}  // namespace kernel

// A host export: the body reads its arguments from a and returns r3.
#define GUEST_EXPORT(lib, ord, name)                                                                         \
    static uint64_t gimpl_##name(PPCContext& ctx, const ::kernel::Args& a);                                 \
    static void gentry_##name(PPCContext& ctx, uint8_t*) {                                            \
        static const bool trace = lib == ::kernel::Library::Xam && std::getenv("DTRX_XAM_TRACE");             \
        uint32_t r3 = uint32_t(ctx.r[3]), r4 = uint32_t(ctx.r[4]), r5 = uint32_t(ctx.r[5]), r6 = uint32_t(ctx.r[6]); \
        ctx.r[3] = gimpl_##name(ctx, ::kernel::Args{ctx});                                                   \
        if (trace) ::kernel::TraceExport(#name, r3, r4, r5, r6, uint32_t(ctx.r[3]), uint32_t(ctx.lr));        \
    }                                                                                                       \
    static const bool greg_##name = (::kernel::RegisterExport(lib, ord, gentry_##name), true);              \
    static uint64_t gimpl_##name([[maybe_unused]] PPCContext& ctx, [[maybe_unused]] const ::kernel::Args& a)

#define KERNEL_EXPORT(ord, name) GUEST_EXPORT(::kernel::Library::Kernel, ord, name)
#define XAM_EXPORT(ord, name) GUEST_EXPORT(::kernel::Library::Xam, ord, name)
#define XBDM_EXPORT(ord, name) GUEST_EXPORT(::kernel::Library::Xbdm, ord, name)

// kernel variable exported by address
#define KERNEL_DATA(ord, name, size) \
    static const uint32_t kdata_##name = ::kernel::RegisterData(::kernel::Library::Kernel, ord, size)
