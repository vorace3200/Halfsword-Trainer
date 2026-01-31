#include "Engine.hpp"
#include "D3D12Hook.hpp"
#include "../Utils/Console.hpp"
#include <thread>

namespace Core {
    Engine& Engine::Get() {
        static Engine instance;
        return instance;
    }

    void Engine::Initialize() {
        Utils::Console::Allocate();
        D3D12Hook::Get()->Initialize();
        m_Running = true;
        MainLoop();
    }

    void Engine::Shutdown() {
        m_Running = false;
        D3D12Hook::Get()->Shutdown();
        Utils::Console::Free();
    }

    void Engine::MainLoop() {
        while (m_Running) {
            if (GetAsyncKeyState(VK_END) & 1) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        Shutdown();
    }
}
