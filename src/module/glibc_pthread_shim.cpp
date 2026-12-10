/**
 * @file glibc_pthread_shim.cpp
 * @brief 为 glibc < 2.30 补齐 GCC 10+ libstdc++ 引用的两个 pthread 函数。
 *
 * GCC 10 起的 libstdc++ 在 <mutex>/<condition_variable> 里直接调用
 * pthread_mutex_clocklock / pthread_cond_clockwait（glibc 2.30 引入）。
 * 在更旧的发行版（如 Debian buster / glibc 2.28）上编译会报
 * "was not declared in this scope"。
 *
 * 本文件用 glibc 已有的 pthread_mutex_timedlock / pthread_cond_timedwait
 * 按相同语义实现它们，声明见 glibc_pthread_shim.h（CMake 通过 -include
 * 强制包含，使 libstdc++ 头文件能看到）。
 *
 * 注意：只支持 CLOCK_REALTIME / CLOCK_MONOTONIC 两种时钟（libstdc++ 仅使用
 * 这两种），其他时钟返回 EINVAL。
 */
#include "glibc_pthread_shim.h"

#include <errno.h>

namespace {

/// 把 clockid 指定的绝对超时换算成 CLOCK_REALTIME 的绝对超时。
int convert_to_realtime(const struct timespec *abs, clockid_t clockid,
                        struct timespec *out) {
  if (clockid == CLOCK_REALTIME) {
    *out = *abs;
    return 0;
  }
  if (clockid != CLOCK_MONOTONIC) {
    // 不支持的时钟：无法准确换算。
    return EINVAL;
  }
  // 用两时钟的当前时刻推导偏移，再把单调时钟的截止点换算到实时时钟。
  struct timespec now_mono;
  struct timespec now_real;
  if (clock_gettime(CLOCK_MONOTONIC, &now_mono) != 0 ||
      clock_gettime(CLOCK_REALTIME, &now_real) != 0) {
    return errno;
  }
  long long delta_ns =
      (static_cast<long long>(abs->tv_sec) - now_mono.tv_sec) * 1000000000LL +
      (static_cast<long long>(abs->tv_nsec) - now_mono.tv_nsec);
  if (delta_ns < 0) {
    delta_ns = 0;
  }
  long long real_ns = static_cast<long long>(now_real.tv_sec) * 1000000000LL +
                      now_real.tv_nsec + delta_ns;
  out->tv_sec = static_cast<time_t>(real_ns / 1000000000LL);
  out->tv_nsec = static_cast<long>(real_ns % 1000000000LL);
  return 0;
}

} // namespace

extern "C" int pthread_cond_clockwait(pthread_cond_t *cond,
                                      pthread_mutex_t *mutex, clockid_t clockid,
                                      const struct timespec *abstime) {
  struct timespec rt;
  int const rc = convert_to_realtime(abstime, clockid, &rt);
  if (rc != 0) {
    return rc;
  }
  return pthread_cond_timedwait(cond, mutex, &rt);
}

extern "C" int pthread_mutex_clocklock(pthread_mutex_t *mutex,
                                       clockid_t clockid,
                                       const struct timespec *abstime) {
  struct timespec rt;
  int const rc = convert_to_realtime(abstime, clockid, &rt);
  if (rc != 0) {
    return rc;
  }
  return pthread_mutex_timedlock(mutex, &rt);
}