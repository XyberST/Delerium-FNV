// Just enough of windows.h to compile src/actor.cpp natively for tools/bones_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
typedef void* HANDLE; typedef const void* LPCVOID; typedef void* LPVOID; typedef size_t SIZE_T;
inline HANDLE GetCurrentProcess() { return nullptr; }
int ReadProcessMemory(HANDLE, LPCVOID, void*, SIZE_T, SIZE_T*);
int WriteProcessMemory(HANDLE, void*, const void*, SIZE_T, SIZE_T*);
typedef int32_t LONG;
