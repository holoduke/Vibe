#pragma once
// macOS only: read before every C++ file of a macOS build (tools/cmake/macos.cmake, -include). The few names of
// Microsoft's runtime and standard library the engine uses, so its files stay as they are. Windows never reads it.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <span>
#include <utility>

#define _fseeki64 fseeko
#define _ftelli64 ftello
#define _popen popen
#define _pclose pclose
extern char** environ;
#define _environ environ
inline int _putenv_s(const char* name, const char* value) { return ::setenv(name, value, 1); }

// Apple's standard library has no std::atomic<std::shared_ptr> yet.
#if !defined(__cpp_lib_atomic_shared_ptr)
template <class T>
struct std::atomic<std::shared_ptr<T>> {
    using value_type = std::shared_ptr<T>;
    atomic() = default;
    atomic(value_type v) : value_(std::move(v)) {}
    atomic(const atomic&) = delete;
    atomic& operator=(const atomic&) = delete;
    value_type load(std::memory_order = std::memory_order_seq_cst) const { std::lock_guard lock(mutex_); return value_; }
    void store(value_type v, std::memory_order = std::memory_order_seq_cst) { std::lock_guard lock(mutex_); value_.swap(v); }
    value_type exchange(value_type v, std::memory_order = std::memory_order_seq_cst) { std::lock_guard lock(mutex_); value_.swap(v); return v; }
    operator value_type() const { return load(); }
    void operator=(value_type v) { store(std::move(v)); }
private:
    mutable std::mutex mutex_;
    value_type value_;
};
#endif
