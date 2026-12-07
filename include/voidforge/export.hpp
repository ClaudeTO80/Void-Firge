/// @file export.hpp
/// @brief Symbol visibility for shared-library builds.
///
/// On Windows a shared build needs __declspec(dllexport) while the library itself
/// is compiled, and __declspec(dllimport) in every consumer. Static builds and
/// other platforms expand these macros to nothing.
///
/// CMake defines VOIDFORGE_SHARED (public) for shared builds. Each library defines
/// its own *_BUILDING macro (private) while it is compiled.
#pragma once

#if defined(_WIN32) && defined(VOIDFORGE_SHARED)
#  ifdef VOIDFORGE_DATA_CONTRACT_BUILDING
#    define VOIDFORGE_DATA_API __declspec(dllexport)
#  else
#    define VOIDFORGE_DATA_API __declspec(dllimport)
#  endif
#  ifdef VOIDFORGE_JSON_BUILDING
#    define VOIDFORGE_JSON_API __declspec(dllexport)
#  else
#    define VOIDFORGE_JSON_API __declspec(dllimport)
#  endif
#  ifdef VOIDFORGE_OPTIMIZATION_BUILDING
#    define VOIDFORGE_OPTIMIZATION_API __declspec(dllexport)
#  else
#    define VOIDFORGE_OPTIMIZATION_API __declspec(dllimport)
#  endif
#else
#  define VOIDFORGE_DATA_API
#  define VOIDFORGE_JSON_API
#  define VOIDFORGE_OPTIMIZATION_API
#endif
