#pragma once
#include <cstdlib>
#include <stdlib.h>
inline void* _aligned_malloc(size_t n,size_t a){return aligned_alloc(a,n);}
