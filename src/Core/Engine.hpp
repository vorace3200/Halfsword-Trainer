#pragma once
#include <Windows.h>

namespace Core {
    class Engine {
    public:
        static Engine& Get();
        void Initialize();
        void Shutdown();

    private:
        Engine() = default;
        ~Engine() = default;
        
        Engine(const Engine&) = delete;
        Engine& operator=(const Engine&) = delete;

        void MainLoop();
        bool m_Running = false;
    };
}
