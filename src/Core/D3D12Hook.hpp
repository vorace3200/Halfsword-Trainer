#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdint>
#include <Windows.h>

namespace Core {
    class D3D12Hook {
    public:
        static D3D12Hook* Get();
        
        void Initialize();
        void Shutdown();
        
    private:
        D3D12Hook();
        ~D3D12Hook();
        
        static HRESULT WINAPI PresentWrapper(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags);
        HRESULT Present(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags);
        
        void Render(IDXGISwapChain* swapChain);
        void InitImGui(IDXGISwapChain* swapChain);
        void CreateRenderTarget(IDXGISwapChain* swapChain);
        void CleanupRenderTarget();
        void WaitForGPU();
        
        std::uintptr_t commandQueueOffset_ = 0;
        std::uint64_t presentPointer_ = 0;
        std::uint64_t presentTrampoline_ = 0;
        
        Microsoft::WRL::ComPtr<ID3D12Device> device_;
        Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue_;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_;
        Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator_;
        Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
        Microsoft::WRL::ComPtr<ID3D12Resource> renderTargets_[2];
        
        HANDLE fenceEvent_ = nullptr;
        UINT64 fenceValue_ = 0;
        UINT frameIndex_ = 0;
        UINT rtvDescriptorSize_ = 0;
        
        HWND window_ = nullptr;
        bool initialized_ = false;
        bool imguiInitialized_ = false;
    };
}
