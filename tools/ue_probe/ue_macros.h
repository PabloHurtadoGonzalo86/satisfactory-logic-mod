// Force-included before every core file by the "unreal-toolchains" job in .github/workflows/core-ci.yml.
// Unreal force-includes the module's shared PCH into every .cpp of the plugin, so the core copy in
// mod/SatisfactoryLogic sees Unreal's macros and global typedefs. This header recreates the ones most likely to
// collide with ordinary identifiers (names as in UE 5.6 Core: Misc/AssertionMacros.h, HAL/Platform.h,
// Math/UnrealMathUtility.h, UObject/ObjectMacros.h), so a clash fails in minutes instead of in the hour-long
// Unreal build. Definitions are simplified: only the names matter, not what they expand to.
#pragma once

#define check(expr) ((void)(expr))
#define checkf(expr, ...) ((void)(expr))
#define checkSlow(expr) ((void)0)
#define checkfSlow(expr, ...) ((void)0)
#define checkNoEntry() ((void)0)
#define checkNoReentry() ((void)0)
#define checkNoRecursion() ((void)0)
#define verify(expr) ((void)(expr))
#define verifyf(expr, ...) ((void)(expr))
#define ensure(expr) (!!(expr))
#define ensureMsgf(expr, ...) (!!(expr))
#define ensureAlways(expr) (!!(expr))
#define ensureAlwaysMsgf(expr, ...) (!!(expr))
#define unimplemented() ((void)0)
#define TEXT(x) L##x
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#define IN
#define OUT
#define FORCEINLINE inline
#define FORCENOINLINE
#define RESTRICT
#define ABSTRACT
#define VARARGS
#define CDECL
#define STDCALL
#define DLLEXPORT
#define DLLIMPORT
#define CONSTEXPR constexpr
#define UE_ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define ANONYMOUS_VARIABLE(Name) Name
#define PURE_VIRTUAL(func, ...) { }
#define GENERATED_BODY(...)
#define UPROPERTY(...)
#define UFUNCTION(...)
#define USTRUCT(...)
#define UCLASS(...)
#define UENUM(...)
#define UMETA(...)
#define UPARAM(...)
#define UINTERFACE(...)
#define UE_LOG(...) ((void)0)
#define PI (3.1415926535897932f)
#define SMALL_NUMBER (1.e-8f)
#define KINDA_SMALL_NUMBER (1.e-4f)
#define BIG_NUMBER (3.4e+38f)
#define EULERS_NUMBER (2.71828182845904523536f)
#define INV_PI (0.31830988618f)
#define HALF_PI (1.57079632679f)
#define TWO_PI (6.28318530717f)
#define DELTA (0.00001f)
#define FLOAT_NORMAL_THRESH (0.0001f)
#define MAX_FLT 3.402823466e+38F
#define MAX_uint8 ((uint8)0xff)
#define MAX_uint16 ((uint16)0xffff)
#define MAX_uint32 ((uint32)0xffffffff)
#define MAX_int8 ((int8)0x7f)
#define MAX_int16 ((int16)0x7fff)
#define MAX_int32 ((int32)0x7fffffff)
#define MIN_int32 ((int32)0x80000000)
#define MAX_int64 ((int64)0x7fffffffffffffff)
#define MAX_uint64 ((uint64)0xffffffffffffffff)

typedef unsigned char uint8;
typedef unsigned short int uint16;
typedef unsigned int uint32;
typedef unsigned long long uint64;
typedef signed char int8;
typedef signed short int int16;
typedef signed int int32;
typedef signed long long int64;
typedef char ANSICHAR;
typedef wchar_t WIDECHAR;
typedef wchar_t TCHAR;
enum { INDEX_NONE = -1 };
enum ENoInit { NoInit };
enum EForceInit { ForceInit, ForceInitToZero };
