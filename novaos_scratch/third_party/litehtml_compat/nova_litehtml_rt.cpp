/*
 * Freestanding C++17 ABI + basic_string Instantiation for LiteHTML + Gumbo
 */
#include <stddef.h>
#include <stdint.h>
#include <pthread.h>

/* Force full header instantiation of std::basic_string<char> (-fno-exceptions) */
#include <bits/c++config.h>
#undef _GLIBCXX_EXTERN_TEMPLATE
#define _GLIBCXX_EXTERN_TEMPLATE -1
#include <string>
#include <memory>

template class std::__cxx11::basic_string<char>;

extern "C" {
void *malloc(size_t size);
void  free(void *ptr);
void  abort(void);
}

void *operator new(size_t size) { return malloc(size ? size : 1); }
void *operator new[](size_t size) { return malloc(size ? size : 1); }
void operator delete(void *ptr) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr) noexcept { if (ptr) free(ptr); }
void operator delete(void *ptr, size_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, size_t) noexcept { if (ptr) free(ptr); }
void *operator new(size_t size, const std::nothrow_t &) noexcept { return malloc(size ? size : 1); }
void *operator new[](size_t size, const std::nothrow_t &) noexcept { return malloc(size ? size : 1); }
void *operator new(size_t size, std::align_val_t) { return malloc(size ? size : 1); }
void *operator new[](size_t size, std::align_val_t) { return malloc(size ? size : 1); }
void operator delete(void *ptr, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete(void *ptr, size_t, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, size_t, std::align_val_t) noexcept { if (ptr) free(ptr); }

namespace std {
void __throw_bad_alloc() { abort(); }
void __throw_bad_array_new_length() { abort(); }
void __throw_length_error(const char *) { abort(); }
void __throw_out_of_range(const char *) { abort(); }
void __throw_out_of_range_fmt(const char *, ...) { abort(); }
void __throw_logic_error(const char *) { abort(); }
void __throw_invalid_argument(const char *) { abort(); }
void __throw_bad_function_call() { abort(); }
void __throw_bad_optional_access() { abort(); }
void __throw_system_error(int) { abort(); }
void __glibcxx_assert_fail(const char *, int, const char *, const char *) noexcept { abort(); }
bool _Sp_make_shared_tag::_S_eq(const type_info &) noexcept { return false; }
} // namespace std

extern "C" {
void *__dso_handle = nullptr;
void __cxa_pure_virtual(void) { abort(); }
int  __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
int  __cxa_guard_acquire(uint64_t *g) { return !*reinterpret_cast<volatile char *>(g); }
void __cxa_guard_release(uint64_t *g) { *reinterpret_cast<volatile char *>(g) = 1; }
void __cxa_guard_abort(uint64_t *) {}
int  pthread_mutex_lock(pthread_mutex_t *) { return 0; }
int  pthread_mutex_unlock(pthread_mutex_t *) { return 0; }
} // extern "C"
