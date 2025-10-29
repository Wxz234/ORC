#pragma once

#include "CommandBuffer.h"

#include <d3d12.h>
#include <cstdint>

namespace Orc
{
    class GraphicsDevice
    {
    public:
        GraphicsDevice(const GraphicsDevice&) = delete;
        GraphicsDevice& operator=(const GraphicsDevice&) = delete;
        GraphicsDevice(GraphicsDevice&&) = delete;
        GraphicsDevice& operator=(GraphicsDevice&&) = delete;

        virtual ID3D12Device4* getRawGraphicsDevice() const = 0;
        virtual void present() = 0;
        virtual uint32_t getCurrentFrameIndex() const = 0;
        virtual CommandBuffer* createCommandBuffer(CommandBufferType type) = 0;
        virtual void destroyCommandBuffer(CommandBuffer* commandBuffer) = 0;
        virtual void executeCommandBuffer(CommandBuffer* commandBuffer) = 0;
    protected:
        GraphicsDevice() = default;
        virtual ~GraphicsDevice() = default;
    };

    GraphicsDevice* createGraphicsDevice(HWND hwnd, uint32_t width, uint32_t height);
    void destroyGraphicsDevice(GraphicsDevice* device);
}