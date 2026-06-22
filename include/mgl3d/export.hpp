#pragma once

#if defined(MGL3D_SHARED)
#if defined(_WIN32)
#if defined(MGL3D_BUILDING_LIBRARY)
#define MGL3D_API __declspec(dllexport)
#else
#define MGL3D_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define MGL3D_API __attribute__((visibility("default")))
#else
#define MGL3D_API
#endif
#else
#define MGL3D_API
#endif

