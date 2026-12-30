#pragma once

// XP builds disable compiler TLS guards. Serialize LunaSVG's lazy parser
// tables and font cache across Lister, thumbnails and native playback.
#ifdef SVG_WLX_XP
struct SvgLock
{
    CRITICAL_SECTION section;
    SvgLock() { InitializeCriticalSection(&section); }
    ~SvgLock() { DeleteCriticalSection(&section); }
};
inline SvgLock svg_lock;
struct SvgGuard
{
    SvgGuard() { EnterCriticalSection(&svg_lock.section); }
    ~SvgGuard() { LeaveCriticalSection(&svg_lock.section); }
};
#else
struct SvgGuard {};
#endif
