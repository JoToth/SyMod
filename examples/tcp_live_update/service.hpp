#pragma once
#include <cstddef>

// Demo service ABI. Returned strings are valid only while the call handle lives.
using ServerReply = const char* (*)(const char*);
using ClientRequest = const char* (*)(std::size_t);
