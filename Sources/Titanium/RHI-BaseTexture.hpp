#ifndef TITANIUM_BASE_TEXTURE_H
#define TITANIUM_BASE_TEXTURE_H

#include <span>
#include <optional>
#include <Titanium/RHI-Object.hpp>

namespace TiRHI
{
    template<typename T, typename TDevice>
    class BaseTexture : public Object<T, TDevice>
    {
    public:
        using _Device = TDevice;

        BaseTexture() = delete;
        ~BaseTexture() = default;
        BaseTexture(BaseTexture&&) noexcept = default;
        BaseTexture& operator=(BaseTexture&&) noexcept = default;
        BaseTexture(TDevice& rhi)
            : Object<T, TDevice>(rhi)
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

        uint32_t getLayer() const noexcept
        {
            return m_layer;
        }

        T& seLayer(uint32_t layer)
        {
            m_layer = layer;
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

        std::optional<ResourceState> getUniformState() const
        {
            if (m_subResourceState.empty())
                return std::nullopt;

            const ResourceState first = m_subResourceState.front();
            for (ResourceState state : m_subResourceState)
            {
                if (state != first)
                    return std::nullopt;
            }

            return first;
        }

        std::optional<ResourceState> getUniformState(const TextureSubresourceRange& range) const
        {
            const uint32_t baseLayer = range.getBaseArrayLayer();
            const uint32_t baseMip = range.getBaseMipLevel();
            if (baseLayer >= getLayer() || baseMip >= getLevel())
                return std::nullopt;

            const uint32_t layerCount = range.getArrayLayerCount() == TextureSubresourceRange::All
                                            ? getLayer() - baseLayer
                                            : range.getArrayLayerCount();
            const uint32_t mipCount = range.getMipLevelCount() == TextureSubresourceRange::All
                                          ? getLevel() - baseMip
                                          : range.getMipLevelCount();

            if (layerCount == 0 || mipCount == 0 || layerCount > getLayer() - baseLayer ||
                mipCount > getLevel() - baseMip)
                return std::nullopt;

            const ResourceState first = getState(baseMip, baseLayer);

            for (uint32_t layer = baseLayer; layer < baseLayer + layerCount; layer++)
            {
                for (uint32_t mip = baseMip; mip < baseMip + mipCount; mip++)
                {
                    if (getState(mip, layer) != first)
                        return std::nullopt;
                }
            }

            return first;
        }

        ResourceState getState(uint32_t level, uint32_t layer) const
        {
            const uint32_t mipCount = getLevel();
            assert(level < mipCount);
            assert(layer < getLayer());

            return m_subResourceState[static_cast<std::size_t>(layer) * mipCount + level];
        }

        std::span<const ResourceState> getStates() const
        {
            return m_subResourceState;
        }

        T& setState(uint32_t level, uint32_t layer, ResourceState resourceState)
        {
            const uint32_t mipCount = getLevel();
            assert(level < mipCount);
            assert(layer < getLayer());
            m_subResourceState[static_cast<std::size_t>(layer) * mipCount + level] = resourceState;
            return static_cast<T&>(*this);
        }

        T& setState(ResourceState resourceState)
        {
            std::fill(m_subResourceState.begin(), m_subResourceState.end(), resourceState);
            return static_cast<T&>(*this);
        }

        T& setState(TextureSubresourceRange range, ResourceState resourceState)
        {
            const size_t mipCount = getLevel();
            const size_t layerCount = getLayer();

            const size_t baseMip = range.getBaseMipLevel();
            const size_t baseLayer = range.getBaseArrayLayer();

            assert(baseMip <= mipCount && baseLayer <= layerCount);

            const auto requestedMips = range.getMipLevelCount();
            const auto requestedLayers = range.getArrayLayerCount();

            const size_t rangeMipCount =
                requestedMips == TextureSubresourceRange::All ? mipCount - baseMip : static_cast<size_t>(requestedMips);

            const size_t rangeLayerCount = requestedLayers == TextureSubresourceRange::All
                                               ? layerCount - baseLayer
                                               : static_cast<size_t>(requestedLayers);

            assert(rangeMipCount <= mipCount - baseMip);
            assert(rangeLayerCount <= layerCount - baseLayer);

            for (size_t layer = baseLayer; layer < baseLayer + rangeLayerCount; ++layer)
            {
                for (size_t mip = baseMip; mip < baseMip + rangeMipCount; ++mip)
                {
                    m_subResourceState[layer * mipCount + mip] = resourceState;
                }
            }

            return static_cast<T&>(*this);
        }

        bool isValidRange(const TextureSubresourceRange& range) const
        {
            const uint32_t baseLayer = range.getBaseArrayLayer();
            const uint32_t baseMip = range.getBaseMipLevel();
            if (baseLayer >= getLayer() || baseMip >= getLevel())
            {
                RHI_LOG_ERROR(std::format(L"Cannot transition texture '{}': subresource range is out of bounds.",
                                          this->getNameW()),
                              T::Api);
                return false;
            }

            const uint32_t layerCount = range.getArrayLayerCount() == TextureSubresourceRange::All
                                            ? getLayer() - baseLayer
                                            : range.getArrayLayerCount();
            const uint32_t mipCount = range.getMipLevelCount() == TextureSubresourceRange::All
                                          ? getLevel() - baseMip
                                          : range.getMipLevelCount();

            if (layerCount == 0 || mipCount == 0 || layerCount > getLayer() - baseLayer ||
                mipCount > getLevel() - baseMip)
            {
                RHI_LOG_ERROR(std::format(L"Cannot transition texture '{}': subresource range is out of bounds.",
                                          this->getNameW()),
                              T::Api);
                return false;
            }

            return true;
        }

        bool onBuild()
        {
            m_subResourceState.resize(getLevel() * getLayer(), ResourceState::Undefined);
            return true;
        }

    protected:
        uint32_t m_width = 0;

        uint32_t m_height = 0;

        uint32_t m_level = 1;

        uint32_t m_layer = 1;

        TextureType m_type = TextureType::Texture2D;

        TextureFlags m_flags;

        Format m_format = Format::R8G8B8A8UNorm;

        SampleCount m_sampleCount = SampleCount::Count1;

        std::vector<ResourceState> m_subResourceState;
    };

} // namespace TiRHI

#endif // TITANIUM_BASE_TEXTURE_H
