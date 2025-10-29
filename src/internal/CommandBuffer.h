#pragma once

#include "CommandBuffer.h"
#include "internal/GraphicsDef.h"

#include <d3d12.h>
#include <wrl.h>
#include <cstdint>

namespace Orc
{
    namespace detail
    {
        class CommandBufferImpl : public CommandBuffer
        {
        public:
            CommandBufferImpl(const CommandBufferImpl&) = delete;
            CommandBufferImpl& operator=(const CommandBufferImpl&) = delete;
            CommandBufferImpl(CommandBufferImpl&&) = delete;
            CommandBufferImpl& operator=(CommandBufferImpl&&) = delete;

            CommandBufferImpl(ID3D12Device4* device, CommandBufferType type)
            {
                D3D12_COMMAND_LIST_TYPE d3dType = D3D12_COMMAND_LIST_TYPE_DIRECT;
                switch (type)
                {
                case CommandBufferType::Graphics:
                    d3dType = D3D12_COMMAND_LIST_TYPE_DIRECT;
                    break;
                case CommandBufferType::Copy:
                    d3dType = D3D12_COMMAND_LIST_TYPE_COPY;
                    break;
                case CommandBufferType::Compute:
                    d3dType = D3D12_COMMAND_LIST_TYPE_COMPUTE;
                    break;
                default:
                    d3dType = D3D12_COMMAND_LIST_TYPE_DIRECT;
                    break;
                }

                for (int i = 0; i < SWAPCHAIN_IMAGE_COUNT; ++i)
                {
                    device->CreateCommandAllocator(d3dType, IID_PPV_ARGS(&mCommandAllocators[i]));
                }
                device->CreateCommandList1(0, d3dType, D3D12_COMMAND_LIST_FLAG_NONE, IID_PPV_ARGS(&mCommandList));

                mType = type;
            }

            virtual ~CommandBufferImpl() = default;
            virtual void begin()
            {
                mCommandAllocators[mCurrentImageIndex]->Reset();
                mCommandList->Reset(mCommandAllocators[mCurrentImageIndex].Get(), nullptr);
            }
            virtual void end()
            {
                mCommandList->Close();
            }

            ID3D12GraphicsCommandList* getCommandList() const { return mCommandList.Get(); }

            void changeImageIndex()
            {
                mCurrentImageIndex = (mCurrentImageIndex + 1) % SWAPCHAIN_IMAGE_COUNT;
            }

            virtual CommandBufferType getType() const { return mType; }
        private:
            Microsoft::WRL::ComPtr<ID3D12CommandAllocator> mCommandAllocators[SWAPCHAIN_IMAGE_COUNT];
            Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> mCommandList;

            uint32_t mCurrentImageIndex = 0;
            CommandBufferType mType = CommandBufferType::Graphics;
        };
    }
}