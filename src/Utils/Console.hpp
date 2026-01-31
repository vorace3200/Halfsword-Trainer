#pragma once
#include <Windows.h>
#include <cstdio>

namespace Utils {
    class Console {
    public:
        static void Allocate();
        static void Free();
    private:
        static FILE* m_Stream;
    };
}
