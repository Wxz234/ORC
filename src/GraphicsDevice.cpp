#include "GraphicsDevice.h"
#include "internal/CommandBuffer.h"
#include "internal/GraphicsDef.h"

#include <dxgi1_6.h>
#include <wrl.h>
#include <stdexcept>

namespace Orc
{
    namespace detail
    {
        class GraphicsDeviceImpl : public GraphicsDevice
        {
        public:
            GraphicsDeviceImpl(const GraphicsDeviceImpl&) = delete;
            GraphicsDeviceImpl& operator=(const GraphicsDeviceImpl&) = delete;
            GraphicsDeviceImpl(GraphicsDeviceImpl&&) = delete;
            GraphicsDeviceImpl& operator=(GraphicsDeviceImpl&&) = delete;

            GraphicsDeviceImpl(HWND hwnd, uint32_t width, uint32_t height);
            ~GraphicsDeviceImpl();

            virtual ID3D12Device4* getRawGraphicsDevice() const { return mDevice.Get(); }
            virtual void present();
            virtual uint32_t getCurrentFrameIndex() const { return mFrameIndex; }
            virtual CommandBuffer* createCommandBuffer(CommandBufferType type);
            virtual void destroyCommandBuffer(CommandBuffer* commandBuffer);
            virtual void executeCommandBuffer(CommandBuffer* commandBuffer);
        private:
            void _createSwapChain(HWND hwnd, uint32_t width, uint32_t height);
            void _createRTV();
            void _moveToNextFrame();
            void _wait(CommandBufferType type);

            Microsoft::WRL::ComPtr<IDXGIAdapter4> mAdapter;
            Microsoft::WRL::ComPtr<ID3D12Debug> mDebugController;
            Microsoft::WRL::ComPtr<IDXGIFactory7> mFactory;
            Microsoft::WRL::ComPtr<ID3D12Device4> mDevice;
            Microsoft::WRL::ComPtr<ID3D12CommandQueue> mGraphicsQueue;
            Microsoft::WRL::ComPtr<ID3D12CommandQueue> mCopyQueue;
            Microsoft::WRL::ComPtr<ID3D12CommandQueue> mComputeQueue;
            Microsoft::WRL::ComPtr<IDXGISwapChain4> mSwapChain;
            uint32_t mFrameIndex = 0;

            uint64_t mFenceValue[SWAPCHAIN_IMAGE_COUNT]{};
            Microsoft::WRL::ComPtr<ID3D12Fence1> mFence;
            Microsoft::WRL::Wrappers::Event mEvent;
            uint64_t mCopyFenceValue[SWAPCHAIN_IMAGE_COUNT]{};
            Microsoft::WRL::ComPtr<ID3D12Fence1> mCopyFence;
            Microsoft::WRL::Wrappers::Event mCopyEvent;
            uint64_t mComputeFenceValue[SWAPCHAIN_IMAGE_COUNT]{};
            Microsoft::WRL::ComPtr<ID3D12Fence1> mComputeFence;
            Microsoft::WRL::Wrappers::Event mComputeEvent;

            Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> mRtvHeap;

            uint32_t mRtvDescriptorSize;

            ID3D12Resource* mSwapChainRes[SWAPCHAIN_IMAGE_COUNT]{};

            HMODULE mHD3D12Debug = NULL;
            HMODULE mHDXGIDebug = NULL;
        };

        GraphicsDeviceImpl::GraphicsDeviceImpl(HWND hwnd, uint32_t width, uint32_t height) :
            mEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr)),
            mCopyEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr)),
            mComputeEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr))
        {
            uint32_t factoryFlag = 0;
#ifdef _DEBUG
            if (mHD3D12Debug == NULL)
                mHD3D12Debug = LoadLibraryW(L"D3D12SDKLayers.dll");
            if (mHDXGIDebug == NULL)
                mHDXGIDebug = LoadLibraryW(L"dxgidebug.dll");
            if (mHD3D12Debug)
            {
                D3D12GetDebugInterface(IID_PPV_ARGS(&mDebugController));
                mDebugController->EnableDebugLayer();
            }
            if (mHDXGIDebug)
                factoryFlag = DXGI_CREATE_FACTORY_DEBUG;
#endif
            CreateDXGIFactory2(factoryFlag, IID_PPV_ARGS(&mFactory));
            mFactory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&mAdapter));
            D3D12CreateDevice(mAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&mDevice));

            D3D12_COMMAND_QUEUE_DESC queueDesc{};
            queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
            mDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&mGraphicsQueue));
            queueDesc.Type = D3D12_COMMAND_LIST_TYPE_COPY;
            mDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&mCopyQueue));
            queueDesc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
            mDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&mComputeQueue));

            _createSwapChain(hwnd, width, height);

            mFrameIndex = mSwapChain->GetCurrentBackBufferIndex();
            _createRTV();

            mDevice->CreateFence(mFenceValue[mFrameIndex]++, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&mFence));
            mDevice->CreateFence(mCopyFenceValue[mFrameIndex]++, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&mCopyFence));
            mDevice->CreateFence(mComputeFenceValue[mFrameIndex]++, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&mComputeFence));
        }

        GraphicsDeviceImpl::~GraphicsDeviceImpl()
        {
            _wait(CommandBufferType::Graphics);
            _wait(CommandBufferType::Copy);
            _wait(CommandBufferType::Compute);
            if (mHD3D12Debug)
                FreeLibrary(mHD3D12Debug);
            if (mHDXGIDebug)
                FreeLibrary(mHDXGIDebug);
        }

        void GraphicsDeviceImpl::executeCommandBuffer(CommandBuffer* commandBuffer)
        {
            auto realCmdBuffer = dynamic_cast<detail::CommandBufferImpl*>(commandBuffer);
            if (!realCmdBuffer) return;

            CommandBufferType type = realCmdBuffer->getType();

            ID3D12CommandList* cmdList = realCmdBuffer->getCommandList();
            if (!cmdList) return;

            ID3D12CommandQueue* queue = nullptr;
            switch (type) {
            case CommandBufferType::Graphics:
                queue = mGraphicsQueue.Get();
                break;
            case CommandBufferType::Copy:
                queue = mCopyQueue.Get();
                break;
            case CommandBufferType::Compute:
                queue = mComputeQueue.Get();
                break;
            }

            queue->ExecuteCommandLists(1, &cmdList);
            realCmdBuffer->changeImageIndex();
        }

        void GraphicsDeviceImpl::_createSwapChain(HWND hwnd, uint32_t width, uint32_t height)
        {
            DXGI_SWAP_CHAIN_DESC1 scDesc{};
            scDesc.BufferCount = SWAPCHAIN_IMAGE_COUNT;
            scDesc.Width = width;
            scDesc.Height = height;
            scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            scDesc.SampleDesc.Count = 1;
            scDesc.SampleDesc.Quality = 0;
            scDesc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
            scDesc.Scaling = DXGI_SCALING_STRETCH;
            DXGI_SWAP_CHAIN_FULLSCREEN_DESC fsSwapChainDesc{};
            fsSwapChainDesc.Windowed = TRUE;
            Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain;
            mFactory->CreateSwapChainForHwnd(mGraphicsQueue.Get(), hwnd, &scDesc, &fsSwapChainDesc, nullptr, &swapChain);
            mFactory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
            swapChain.As(&mSwapChain);
        }

        void GraphicsDeviceImpl::_createRTV()
        {
            D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
            rtvHeapDesc.NumDescriptors = SWAPCHAIN_IMAGE_COUNT;
            rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
            mDevice->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&mRtvHeap));
            D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = mRtvHeap->GetCPUDescriptorHandleForHeapStart();
            mRtvDescriptorSize = mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
            for (uint32_t i = 0; i < SWAPCHAIN_IMAGE_COUNT; ++i)
            {
                Microsoft::WRL::ComPtr<ID3D12Resource> renderTarget;
                mSwapChain->GetBuffer(i, IID_PPV_ARGS(&renderTarget));
                mDevice->CreateRenderTargetView(renderTarget.Get(), nullptr, rtvHandle);
                rtvHandle.ptr += mRtvDescriptorSize;
                mSwapChainRes[i] = renderTarget.Get();
            }
        }

        void GraphicsDeviceImpl::_moveToNextFrame()
        {
            const UINT64 currentFenceValue = mFenceValue[mFrameIndex];
            const UINT64 currentCopyFenceValue = mCopyFenceValue[mFrameIndex];
            const UINT64 currentComputeFenceValue = mComputeFenceValue[mFrameIndex];

            mGraphicsQueue->Signal(mFence.Get(), currentFenceValue);
            mCopyQueue->Signal(mCopyFence.Get(), currentCopyFenceValue);
            mComputeQueue->Signal(mComputeFence.Get(), currentComputeFenceValue);

            mFrameIndex = mSwapChain->GetCurrentBackBufferIndex();
            if (mFence->GetCompletedValue() < mFenceValue[mFrameIndex])
            {
                mFence->SetEventOnCompletion(mFenceValue[mFrameIndex], mEvent.Get());
                if (WaitForSingleObjectEx(mEvent.Get(), INFINITE, FALSE) == WAIT_FAILED)
                    throw std::runtime_error("Fail to call WaitForSingleObjectEx");
            }
            if (mCopyFence->GetCompletedValue() < mCopyFenceValue[mFrameIndex])
            {
                mCopyFence->SetEventOnCompletion(mCopyFenceValue[mFrameIndex], mCopyEvent.Get());
                if (WaitForSingleObjectEx(mCopyEvent.Get(), INFINITE, FALSE) == WAIT_FAILED)
                    throw std::runtime_error("Fail to call WaitForSingleObjectEx");
            }
            if (mComputeFence->GetCompletedValue() < mComputeFenceValue[mFrameIndex])
            {
                mComputeFence->SetEventOnCompletion(mComputeFenceValue[mFrameIndex], mComputeEvent.Get());
                if (WaitForSingleObjectEx(mComputeEvent.Get(), INFINITE, FALSE) == WAIT_FAILED)
                    throw std::runtime_error("Fail to call WaitForSingleObjectEx");
            }

            mFenceValue[mFrameIndex] = currentFenceValue + 1;
            mCopyFenceValue[mFrameIndex] = currentCopyFenceValue + 1;
            mComputeFenceValue[mFrameIndex] = currentComputeFenceValue + 1;
        }

        void GraphicsDeviceImpl::_wait(CommandBufferType type)
        {
            switch (type)
            {
            case CommandBufferType::Graphics:
                mGraphicsQueue->Signal(mFence.Get(), mFenceValue[mFrameIndex]);
                mFence->SetEventOnCompletion(mFenceValue[mFrameIndex], mEvent.Get());
                WaitForSingleObjectEx(mEvent.Get(), INFINITE, FALSE);
                ++mFenceValue[mFrameIndex];
                break;
            case CommandBufferType::Copy:
                mCopyQueue->Signal(mCopyFence.Get(), mCopyFenceValue[mFrameIndex]);
                mCopyFence->SetEventOnCompletion(mCopyFenceValue[mFrameIndex], mCopyEvent.Get());
                WaitForSingleObjectEx(mCopyEvent.Get(), INFINITE, FALSE);
                ++mCopyFenceValue[mFrameIndex];
                break;
            case CommandBufferType::Compute:
                mComputeQueue->Signal(mComputeFence.Get(), mComputeFenceValue[mFrameIndex]);
                mComputeFence->SetEventOnCompletion(mComputeFenceValue[mFrameIndex], mComputeEvent.Get());
                WaitForSingleObjectEx(mComputeEvent.Get(), INFINITE, FALSE);
                ++mComputeFenceValue[mFrameIndex];
                break;
            }
        }

        void GraphicsDeviceImpl::present()
        {
            mSwapChain->Present(1, 0);
            _moveToNextFrame();
        }

        CommandBuffer* GraphicsDeviceImpl::createCommandBuffer(CommandBufferType type)
        {
            return new detail::CommandBufferImpl(mDevice.Get(), type);
        }

        void GraphicsDeviceImpl::destroyCommandBuffer(CommandBuffer* commandBuffer)
        {
            auto realCmdBuffer = dynamic_cast<detail::CommandBufferImpl*>(commandBuffer);
            delete realCmdBuffer;
        }
    }
}