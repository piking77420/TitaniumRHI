#ifndef TITANIUM_BASE_TEXTURE_H
#define TITANIUM_BASE_TEXTURE_H

#include <Titanium/RHI-Resource.hpp>

namespace TiRHI
{
    template<typename T, typename TDevice>
    class BaseTexture : public Resource<T, TDevice>
    {
    public:
        using _Device = TDevice;

        BaseTexture() = delete;
        ~BaseTexture() = default;
        BaseTexture(BaseTexture&&) noexcept = default;
        BaseTexture& operator=(BaseTexture&&) noexcept = default;
        BaseTexture(TDevice& rhi)
            : Resource<T, TDevice>(rhi)
        {
        }

        uint32_t getWidth() const noexcept
        {
            return m_width;
        }

        T& setWidth(uint32_t width)
        {
            m_width = width;
            return static_cast<T&>(*this);
        }

        uint32_t getHeight() const noexcept
        {
            return m_height;
        }

        T& setHeight(uint32_t height)
        {
            m_height = height;
            return static_cast<T&>(*this);
        }

        uint32_t getLevel() const noexcept
        {
            return m_level;
        }

        T& setLevel(uint32_t level)
        {
            m_level = level;
            return static_cast<T&>(*this);
        }

        TextureType getType() const noexcept
        {
            return m_type;
        }

        T& setType(TextureType type)
        {
            m_type = type;
            return static_cast<T&>(*this);
        }

        TextureFlags getFlags() const noexcept
        {
            return m_flags;
        }

        T& setFlags(TextureFlags flags)
        {
            m_flags = flags;
            return static_cast<T&>(*this);
        }

        Format getFormat() const noexcept
        {
            return m_format;
        }

        T& setFormat(Format format)
        {
            m_format = format;
            return static_cast<T&>(*this);
        }

        SampleCount getSampleCount() const noexcept
        {
            return m_sampleCount;
        }

        T& setSampleCount(SampleCount sampleCount)
        {
            m_sampleCount = sampleCount;
            return static_cast<T&>(*this);
        }

        uint64_t getTotalBytesSize() const
        {
            // TODO HANDLE LEVEL AND DEPTH
            return TiRHI::pixelSizeFromFormat(getFormat()) * getWidth() * getHeight();
        }

        T& set(AttachmentDescriptor& attachemetDescriptor) noexcept
        {
            attachemetDescriptor.setFormat(getFormat()).setSampleCount(getSampleCount());

            return static_cast<T&>(*this);
        }

    protected:
        uint32_t m_width = 0;

        uint32_t m_height = 0;

        uint32_t m_level = 1;

        TextureType m_type = TextureType::Texture2D;

        TextureFlags m_flags;

        Format m_format = Format::R8G8B8A8UNorm;

        SampleCount m_sampleCount = SampleCount::Count1;
    };

} // namespace TiRHI

#endif // TITANIUM_BASE_TEXTURE_H
