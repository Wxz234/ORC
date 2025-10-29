#pragma once

namespace Orc
{
    enum class CommandBufferType
    {
        Graphics,
        Compute,
        Copy,
    };

    class CommandBuffer
    {
    public:
        CommandBuffer(const CommandBuffer&) = delete;
        CommandBuffer& operator=(const CommandBuffer&) = delete;
        CommandBuffer(CommandBuffer&&) = delete;
        CommandBuffer& operator=(CommandBuffer&&) = delete;

        virtual void begin() = 0;
        virtual void end() = 0;

    protected:
        CommandBuffer() = default;
        virtual ~CommandBuffer() = default;
    };
}