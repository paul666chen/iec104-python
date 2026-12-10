/**
 * @file glibc_pthread_shim.h
 * @brief 为 glibc < 2.30 声明 GCC 10+ libstdc++ 需要的两个 pthread 函数。
 *
 * 用法：在编译目标里 -include 本头文件（CMake 的
 * target_compile_options(... -include path)），使 libstdc++ 的
 * <mutex>/<condition_variable> 能看到声明；实现见 glibc_pthread_shim.cpp。
 */
#ifndef C104_GLIBC_PTHREAD_SHIM_H
#define C104_GLIBC_PTHREAD_SHIM_H

#include <pthread.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

int pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                           clockid_t clockid,
                           const struct timespec *abstime);

int pthread_mutex_clocklock(pthread_mutex_t *mutex, clockid_t clockid,
                            const struct timespec *abstime);

#ifdef __cplusplus
}
#endif

#endif // C104_GLIBC_PTHREAD_SHIM_H