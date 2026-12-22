#include <Private/TimeStampManager.hpp>
#include <Titanium/RHITypes.hpp>
#include <Vulkan/Vulkan-RHI.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Vulkan-CommandList.hpp>

namespace TiRHI::Vulkan::Private
{
    TimeStampManager::TimeStampManager(CommandList& cmdList)
        : TiRHI::Private::BaseTimeStampManager<TimeStampManager, CommandList, Device>(cmdList)
    {
    }

    bool TimeStampManager::buildImpl()
    {
        vk::Device device = getDevice().getNativeDevice();
        if (device == VK_NULL_HANDLE)
            return false;
        m_timeStampPeriod = getDevice().getSourceAdapter(getRHI()).getProperties().limits.timeStampPeriod;
        vk::QueryPoolCreateInfo vkQueryPoolCreateInfo = {};
        vkQueryPoolCreateInfo.setQueryType(vk::QueryType::eTimestamp).setQueryCount(MaxTimeStampQueryCount);

        for (size_t i = 0; i < getRHI().getFrameInFlight(); i++)
        {
            m_pools[i] = device.createQueryPoolUnique(vkQueryPoolCreateInfo);

            if (!m_pools[i])
                return false;

            device.resetQueryPool(m_pools[i].get(), 0, MaxTimeStampQueryCount);

            const std::string name = std::string(getName()) + std::to_string(i);
            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            nameInfo.objectType = vk::ObjectType::eQueryPool;
            nameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkQueryPool>(m_pools[i].get()));
            nameInfo.pObjectName = name.data();

            device.setDebugUtilsObjectNameEXT(nameInfo);
        }

        return true;
    }

    void TimeStampManager::beginFrameImpl()
    {
        const size_t currentFrame = getRHI().getCurrentFrameSlot();
        TimeStampContext& recorded = getRecordedTimeStampContext();
        std::vector<TimeStamp>& collected = m_collectedTimeStamps[currentFrame];
        vk::Device device = getDevice().getNativeDevice();
        if (device == VK_NULL_HANDLE)
            return;
        vk::CommandBuffer cmd = getCommandList().getcurrentFrameCmb();
        if (cmd == VK_NULL_HANDLE)
            return;

        collected.clear();
        m_queryResults.clear();
        if (recorded.queryCount != 0 && recorded.resolvedQueryCount == recorded.queryCount)
        {
            auto& pool = m_pools[currentFrame];
            m_queryResults.resize(recorded.queryCount);
            const size_t resultSize = m_queryResults.size();
            const size_t typeSize = sizeof(uint64_t);
            const vk::Result result = static_cast<vk::Result>(
                device.getQueryPoolResults(pool.get(), 0, static_cast<uint32_t>(resultSize), typeSize * resultSize,
                                           m_queryResults.data(), typeSize, vk::QueryResultFlagBits::e64));

            if (result == vk::Result::eSuccess)
            {
                for (size_t i = 0; i < recorded.timeStamps.size(); i++)
                {
                    if (!recorded.complete[i])
                        continue;

                    TimeStamp stamp = recorded.timeStamps[i];
                    stamp.start = m_queryResults[i * 2];
                    stamp.end = m_queryResults[i * 2 + 1];
                    if (stamp.end < stamp.start)
                    {
                        RHI_LOG_ERROR(L"Timestamp end precedes its start", RhiApi::Vulkan);
                        continue;
                    }

                    stamp.elapsed = stamp.end - stamp.start;
                    stamp.timeInNanoSecond = static_cast<float>(static_cast<double>(stamp.elapsed) * m_timeStampPeriod);
                    collected.emplace_back(std::move(stamp));
                }
            }
            else if (result != vk::Result::eNotReady)
            {
                VulkanCheckErrorStatus(result);
            }
            device.resetQueryPool(pool.get(), 0, MaxTimeStampQueryCount);
        }
        else if (recorded.queryCount != 0)
        {
            RHI_LOG_ERROR(L"Timestamp queries were not fully resolved before frame reuse", RhiApi::Vulkan);
        }
    }

    void TimeStampManager::onNewTimeStampImpl(std::string_view name)
    {
        vk::CommandBuffer cmd = getCommandList().getcurrentFrameCmb();

        if (cmd == VK_NULL_HANDLE)
            return;

        std::optional<size_t> index = startTimeStamp(name);

        if (index)
            cmd.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, m_pools[getRHI().getCurrentFrameSlot()].get(),
                               *index);
    }

    void TimeStampManager::onEndTimeStampImpl()
    {
        vk::CommandBuffer cmd = getCommandList().getcurrentFrameCmb();

        if (cmd == VK_NULL_HANDLE)
            return;

        std::optional<size_t> index = stopTimeStamp();

        if (index)
            cmd.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, m_pools[getRHI().getCurrentFrameSlot()].get(),
                               *index);
    }

    void TimeStampManager::resolveImpl()
    {
        TimeStampContext& recorded = getRecordedTimeStampContext();
        if (!recorded.openScopes.empty())
        {
            RHI_LOG_ERROR(L"Timestamp scope is still open when closing the command list", RhiApi::Vulkan);
            return;
        }

        recorded.resolvedQueryCount = recorded.queryCount;
    }

} // namespace TiRHI::Vulkan::Private
