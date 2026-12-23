#pragma once
#include <cstdlib>

#if defined(SYMOD_TEST_GCOV)
extern "C" void __gcov_dump();
#endif

// Fork-based death/exception contracts deliberately bypass normal teardown.
[[noreturn]] inline void test_process_exit(int status) {
#if defined(SYMOD_TEST_GCOV)
    __gcov_dump();
#endif
    std::_Exit(status);
}
