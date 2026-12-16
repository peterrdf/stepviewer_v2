#ifndef PLATFORM_CONFIG_H
#define PLATFORM_CONFIG_H

/**
 * @file platform_config.h
 * @brief Platform-specific configuration and includes for Tree3DGenerator
 */

// Platform detection
#if defined(_WIN32) || defined(_WIN64)
    #define PLATFORM_WINDOWS 1
    #define PLATFORM_LINUX 0
    #define PLATFORM_MACOS 0
    #define PLATFORM_POSIX 0
#elif defined(__linux__)
    #define PLATFORM_WINDOWS 0
    #define PLATFORM_LINUX 1
    #define PLATFORM_MACOS 0
    #define PLATFORM_POSIX 1
#elif defined(__APPLE__)
    #define PLATFORM_WINDOWS 0
    #define PLATFORM_LINUX 0
    #define PLATFORM_MACOS 1
    #define PLATFORM_POSIX 1
#else
    #define PLATFORM_WINDOWS 0
    #define PLATFORM_LINUX 0
    #define PLATFORM_MACOS 0
    #define PLATFORM_POSIX 0
    #error "Unsupported platform"
#endif

// Standard library includes
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <iostream>
#include <vector>
#include <string>
#include <memory>

// Optional: Use exceptions for better error handling
#ifndef USE_EXCEPTIONS
    #define USE_EXCEPTIONS 0
#endif

#if USE_EXCEPTIONS
    #include <stdexcept>
#endif

// RDF Geometry Kernel includes
#include "engine.h"

// Namespace helpers
namespace tree_generator {

// Platform-specific print functions
#if PLATFORM_WINDOWS
    inline int print(const char* format, ...) {
        char buffer[1024];
        va_list args;
        va_start(args, format);
        int result = vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        return std::puts(buffer);
    }
#else
    inline int print(const char* format, ...) {
        va_list args;
        va_start(args, format);
        int result = vprintf(format, args);
        va_end(args);
        return result;
    }
#endif

// Safe string copy
inline void safeCopy(char* dest, size_t destSize, const char* src) {
    if (dest && src && destSize > 0) {
        strncpy(dest, src, destSize - 1);
        dest[destSize - 1] = '\0';
    }
}

// Safe string copy with length
inline void safeCopy(char* dest, size_t destSize, const char* src, size_t srcLen) {
    if (dest && src && destSize > 0) {
        size_t copyLen = (srcLen < destSize - 1) ? srcLen : destSize - 1;
        strncpy(dest, src, copyLen);
        dest[destSize - 1] = '\0';
    }
}

// Null-safe pointer check
template<typename T>
inline bool isNull(T* ptr) {
    return (ptr == nullptr);
}

// Exception class for errors
#if USE_EXCEPTIONS
class TreeGeneratorException : public std::runtime_error {
public:
    explicit TreeGeneratorException(const std::string& msg)
        : std::runtime_error(msg) {}
};
#endif

} // namespace tree_generator

#endif // PLATFORM_CONFIG_H