#include <Private/TimeStampManager.hpp>

namespace TiRHI::Vulkan::Private
{
    bool TimeStampManager::build(vk::Device device, size_t frameInFlight, std::string_view baseName)
    {
        vk::QueryPoolCreateInfo vkQueryPoolCreateInfo = {};
        vkQueryPoolCreateInfo.setQueryType(vk::QueryType::eTimestamp).setQueryCount(MaxTimeStampQueryCount);

        for (size_t i = 0; i < frameInFlight; i++)
        {
            m_pools[i] = device.createQueryPoolUnique(vkQueryPoolCreateInfo);
             
            if (!m_pools[i])
                return false;

            device.resetQueryPool(m_pools[i].get(), 0, MaxTimeStampQueryCount);

            const std::string name = std::string(baseName) + std::to_string(i);
            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            nameInfo.objectType = vk::ObjectType::eQueryPool;
            nameInfo.objectHandle =
                reinterpret_cast<uint64_t>(static_cast<VkQueryPool>(m_pools[i].get()));
            nameInfo.pObjectName = name.data();

            device.setDebugUtilsObjectNameEXT(nameInfo);
        }

        return true;
    }

    void TimeStampManager::beginFrame(vk::Device device, size_t currentFrame, float timeStampPeriod)
    {
        if (m_timeStampContexts.size() <= currentFrame)
            return;
        {
            auto& context = getRecordedContext(currentFrame);
            auto& pool = m_pools[currentFrame];

            if (context.timeStampResults.empty())
                return;

            const size_t resultSize = context.timeStampResults.size();
            const size_t typeSize = sizeof(uint64_t);
            const vk::Result result = static_cast<vk::Result>(
                device.getQueryPoolResults(pool.get(), 0, static_cast<uint32_t>(resultSize), typeSize * resultSize,
                                           context.timeStampResults.data(), typeSize, vk::QueryResultFlagBits::e64));

            if (result == vk::Result::eSuccess)
            {
                assert((context.timeStampResults.size() % 2) == 0);
                if ((context.timeStampResults.size() % 2) != 0)
                {
                    RHI_LOG_ERROR(L"Missmacht call beginTimeStamp and endTimeStamp", RhiApi::Vulkan);
                    return;
                }
                size_t scopeIndex = 0;
                for (size_t i = 0; i < context.timeStamp.size(); i++)
                {
                    const uint64_t begin = context.timeStampResults[scopeIndex];
                    const uint64_t end = context.timeStampResults[scopeIndex + 1];

                    context.timeStamp[i].start = begin;
                    context.timeStamp[i].end = end;
                    context.timeStamp[i].elapsed = context.timeStamp[i].end - context.timeStamp[i].start;
                    assert(context.timeStamp[i].end >= context.timeStamp[i].start);
                    context.timeStamp[i].timeInNanoSecond =
                        static_cast<uint64_t>(static_cast<double>(context.timeStamp[i].elapsed) * timeStampPeriod);

                    scopeIndex += 2;
                }
                m_collectedTimeStamps[currentFrame] = std::move(context.timeStamp);
            }
            else if (result != vk::Result::eNotReady)
            {
                VulkanCheckErrorStatus(result);
            }
            device.resetQueryPool(pool.get(), 0, MaxTimeStampQueryCount);
        }
      
        {

            auto& context = getRecordedContext(currentFrame);
            context.timeStamp.clear();
            context.timeStampResults.clear();
        }
    }

    void TimeStampManager::onNewTimeStamp(vk::CommandBuffer cmdBuffer, std::string_view name, size_t currentFrame)
    {
        auto& context = getRecordedContext(currentFrame);

        const size_t index = context.timeStamp.size();
        const uint32_t queryIndex = static_cast<uint32_t>(index * 2);

        if (queryIndex + 1 >= MaxTimeStampQueryCount)
        {
            RHI_LOG_ERROR(L"Timestamp query pool overflow", RhiApi::Vulkan);

            // Preserve begin/end matching even when the pool is full.
            context.openScopes.push_back(SIZE_MAX);
            return;
        }

        auto& stamp = context.timeStamp.emplace_back();
        stamp.name = std::string(name);

        context.timeStampResults.resize(queryIndex + 2);
        context.openScopes.push_back(index);

        cmdBuffer.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, m_pools[currentFrame].get(), queryIndex);
    }

    void TimeStampManager::onEndTimeStamp(vk::CommandBuffer cmdBuffer, size_t currentFrame)
    {
        auto& context = getRecordedContext(currentFrame);

        if (context.openScopes.empty())
        {
            RHI_LOG_ERROR(L"No open timestamp scope", RhiApi::Vulkan);
            return;
        }

        const size_t index = context.openScopes.back();
        context.openScopes.pop_back();

        if (index == SIZE_MAX)
            return;

        const uint32_t queryIndex = static_cast<uint32_t>(index * 2 + 1);

        cmdBuffer.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, m_pools[currentFrame].get(), queryIndex);
    }


    std::vector<TimeStamp> TimeStampManager::collect(size_t currentFrame) const
    {
        return m_collectedTimeStamps[currentFrame];
    }

    TimeStampContext& TimeStampManager::getRecordedContext(size_t currentFrame)
    {
        return m_timeStampContexts[currentFrame];
    }
} // namespace TiRHI::Vulkan::Private