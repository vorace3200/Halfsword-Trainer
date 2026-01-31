#include "Console.hpp"

namespace Utils {
    FILE* Console::m_Stream = nullptr;

    void Console::Allocate() {
        AllocConsole();
        freopen_s(&m_Stream, "CONOUT$", "w", stdout);
    }

    void Console::Free() {
        if (m_Stream) fclose(m_Stream);
        FreeConsole();
    }
}
