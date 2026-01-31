#include "D3D12Hook.hpp"
#include <MinHook.h>
#include <imgui.h>
#include <backends/imgui_impl_dx12.h>
#include <backends/imgui_impl_win32.h>
#include "../UI/Menu.hpp"
#include "../Utils/Console.hpp"
#include "d3dx12.h"

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Core {
    typedef HRESULT(WINAPI* PresentPointer)(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags);
    
    D3D12Hook* D3D12Hook::Get() {
        static D3D12Hook hook;
        return &hook;
    }
    
    D3D12Hook::D3D12Hook() {}
    
    D3D12Hook::~D3D12Hook() {
        Shutdown();
    }
    
    void D3D12Hook::Initialize() {
        WNDCLASSEX wc = {0};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProc;
        wc.lpszClassName = L"DX12Temp";
        RegisterClassEx(&wc);
        HWND tempWindow = CreateWindow(wc.lpszClassName, L"", WS_DISABLED, 0, 0, 100, 100, NULL, NULL, NULL, nullptr);
        
        IDXGIFactory4* factory = nullptr;
        CreateDXGIFactory2(0, IID_PPV_ARGS(&factory));
        
        ID3D12Device* tempDevice = nullptr;
        D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&tempDevice));
        
        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        ID3D12CommandQueue* tempQueue = nullptr;
        tempDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&tempQueue));
        
        DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
        swapChainDesc.Width = 100;
        swapChainDesc.Height = 100;
        swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapChainDesc.BufferCount = 2;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        
        IDXGISwapChain1* tempSwapChain1 = nullptr;
        factory->CreateSwapChainForHwnd(tempQueue, tempWindow, &swapChainDesc, nullptr, nullptr, &tempSwapChain1);
        
        IDXGISwapChain3* tempSwapChain3 = nullptr;
        tempSwapChain1->QueryInterface(IID_PPV_ARGS(&tempSwapChain3));
        
        std::uintptr_t* swapChainPointer = reinterpret_cast<std::uintptr_t*>(tempSwapChain3);
        std::uintptr_t* vTable = reinterpret_cast<std::uintptr_t*>(swapChainPointer[0]);
        presentPointer_ = static_cast<std::uint64_t>(vTable[8]);
        
        const char* start = static_cast<char*>(static_cast<void*>(tempSwapChain3));
        for (std::uintptr_t i = 0; i < 512; ++i) {
            if (reinterpret_cast<std::uintptr_t>(tempQueue) == *reinterpret_cast<const std::uintptr_t*>(start + i)) {
                commandQueueOffset_ = i;
                break;
            }
        }
        
        MH_CreateHook(reinterpret_cast<void*>(presentPointer_), PresentWrapper, reinterpret_cast<void**>(&presentTrampoline_));
        MH_EnableHook(reinterpret_cast<void*>(presentPointer_));
        
        tempSwapChain3->Release();
        tempSwapChain1->Release();
        tempQueue->Release();
        tempDevice->Release();
        factory->Release();
        DestroyWindow(tempWindow);
        UnregisterClass(wc.lpszClassName, nullptr);
    }
    
    void D3D12Hook::Shutdown() {
        if (imguiInitialized_) {
            ImGui_ImplDX12_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
        }
        
        CleanupRenderTarget();
        
        if (fenceEvent_) {
            CloseHandle(fenceEvent_);
            fenceEvent_ = nullptr;
        }
        
        MH_DisableHook(reinterpret_cast<void*>(presentPointer_));
        MH_RemoveHook(reinterpret_cast<void*>(presentPointer_));
    }
    
    HRESULT WINAPI D3D12Hook::PresentWrapper(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
        return D3D12Hook::Get()->Present(swapChain, syncInterval, flags);
    }
    
    HRESULT D3D12Hook::Present(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
        if (!initialized_) {
            swapChain->GetDevice(IID_PPV_ARGS(&device_));
            
            const char* start = static_cast<char*>(static_cast<void*>(swapChain));
            commandQueue_ = reinterpret_cast<ID3D12CommandQueue*>(
                *reinterpret_cast<const std::uintptr_t*>(start + commandQueueOffset_));
            
            DXGI_SWAP_CHAIN_DESC desc = {};
            swapChain->GetDesc(&desc);
            window_ = desc.OutputWindow;
            
            InitImGui(swapChain);
            initialized_ = true;
        }
        
        if (imguiInitialized_) {
            Render(swapChain);
        }
        
        return reinterpret_cast<PresentPointer>(presentTrampoline_)(swapChain, syncInterval, flags);
    }
    
    void D3D12Hook::InitImGui(IDXGISwapChain* swapChain) {
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
        heapDesc.NumDescriptors = 2;
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap_));
        
        device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator_));
        device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator_.Get(), nullptr, IID_PPV_ARGS(&commandList_));
        commandList_->Close();
        
        device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
        fenceValue_ = 1;
        fenceEvent_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        
        CreateRenderTarget(swapChain);
        
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        
        ImGui_ImplWin32_Init(window_);
        ImGui_ImplDX12_Init(device_.Get(), 2, DXGI_FORMAT_R8G8B8A8_UNORM, rtvHeap_.Get(),
            rtvHeap_->GetCPUDescriptorHandleForHeapStart(),
            rtvHeap_->GetGPUDescriptorHandleForHeapStart());
        
        imguiInitialized_ = true;
    }
    
    void D3D12Hook::CreateRenderTarget(IDXGISwapChain* swapChain) {
        CleanupRenderTarget();
        
        Microsoft::WRL::ComPtr<IDXGISwapChain3> swapChain3;
        swapChain->QueryInterface(IID_PPV_ARGS(&swapChain3));
        
        D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
        rtvHeapDesc.NumDescriptors = 2;
        rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        device_->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&rtvHeap_));
        
        rtvDescriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        
        CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(rtvHeap_->GetCPUDescriptorHandleForHeapStart());
        
        for (UINT i = 0; i < 2; ++i) {
            swapChain->GetBuffer(i, IID_PPV_ARGS(&renderTargets_[i]));
            device_->CreateRenderTargetView(renderTargets_[i].Get(), nullptr, rtvHandle);
            rtvHandle.Offset(1, rtvDescriptorSize_);
        }
    }
    
    void D3D12Hook::CleanupRenderTarget() {
        for (int i = 0; i < 2; ++i) {
            renderTargets_[i].Reset();
        }
        rtvHeap_.Reset();
    }
    
    void D3D12Hook::Render(IDXGISwapChain* swapChain) {
        Microsoft::WRL::ComPtr<IDXGISwapChain3> swapChain3;
        swapChain->QueryInterface(IID_PPV_ARGS(&swapChain3));
        frameIndex_ = swapChain3->GetCurrentBackBufferIndex();
        
        WaitForGPU();
        
        commandAllocator_->Reset();
        commandList_->Reset(commandAllocator_.Get(), nullptr);
        
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            renderTargets_[frameIndex_].Get(),
            D3D12_RESOURCE_STATE_PRESENT,
            D3D12_RESOURCE_STATE_RENDER_TARGET);
        commandList_->ResourceBarrier(1, &barrier);
        
        CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(rtvHeap_->GetCPUDescriptorHandleForHeapStart(), frameIndex_, rtvDescriptorSize_);
        commandList_->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);
        commandList_->SetDescriptorHeaps(1, rtvHeap_.GetAddressOf());
        
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        
        UI::Menu::Render();
        
        ImGui::Render();
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList_.Get());
        
        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            renderTargets_[frameIndex_].Get(),
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT);
        commandList_->ResourceBarrier(1, &barrier);
        
        commandList_->Close();
        
        ID3D12CommandList* commandLists[] = {commandList_.Get()};
        commandQueue_->ExecuteCommandLists(1, commandLists);
    }
    
    void D3D12Hook::WaitForGPU() {
        commandQueue_->Signal(fence_.Get(), fenceValue_);
        
        if (fence_->GetCompletedValue() < fenceValue_) {
            fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
            WaitForSingleObject(fenceEvent_, INFINITE);
        }
        
        ++fenceValue_;
    }
}
