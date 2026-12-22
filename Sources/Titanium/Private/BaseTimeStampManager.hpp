#ifndef TITANIUM_PRIVATE_BASE_TIME_STAMP_MANAGER_H
#define TITANIUM_PRIVATE_BASE_TIME_STAMP_MANAGER_H

#include <cstddef>
#include <array>
#include <concepts>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include <Titanium/Log.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/RHI-Object.hpp>

namespace TiRHI::Private
{
    template<typename T, typename TCommandList, typename TDevice>
    class BaseTimeStampManager : public Object<T, TDevice>
    {
    public:
        using _Derived = T;
        using _CommandList = TCommandList;
        using _Device = TDevice;

        BaseTimeStampManager() = delete;

        BaseTimeStampManager(_CommandList& cmdList)
            : Object<T, TDevice>(cmdList.getDevice())
            , m_cmdList(cmdList)
        {
            static_assert(std::derived_from<T, BaseTimeStampManager<T, _CommandList, _Device>>);
        }

        ~BaseTimeStampManager() = default;

        bool build()
        {
            if (!this->getRHI().getUseTimeStamp())
                return true;

            return static_cast<T&>(*this).buildImpl();
        }

        void beginFrame()
        {
            if (!this->getRHI().getUseTimeStamp())
            {
                return;
            }

            static_cast<T&>(*this).beginFrameImpl();
            getRecordedTimeStampContext().clear();
        }

        void onNewTimeStamp(std::string_view name)
        {
            if (!this->getRHI().getUseTimeStamp())
            {
                return;
            }

            static_cast<T&>(*this).onNewTimeStampImpl(name);
        }

        void onEndTimeStamp()
        {
            if (!this->getRHI().getUseTimeStamp())
            {
                return;
            }

            static_cast<T&>(*this).onEndTimeStampImpl();
        }

        void resolve()
        {
            if (!this->getRHI().getUseTimeStamp())
            {
                return;
            }

            static_cast<T&>(*this).resolveImpl();
        }

        std::vector<TimeStamp> collect() const
        {
            return m_collectedTimeStamps[this->getRHI().getCurrentFrameSlot()];
        }

    protected:
        struct TimeStampContext
        {
            std::vector<TimeStamp> timeStamps;
            std::vector<bool> complete;
            std::vector<size_t> openScopes;
            size_t queryCount = 0;
            size_t resolvedQueryCount = 0;

            void clear()
            {
                timeStamps.clear();
                complete.clear();
                openScopes.clear();
                queryCount = 0;
                resolvedQueryCount = 0;
            }
        };

        std::optional<size_t> startTimeStamp(std::string_view name)
        {
            auto& recorded = getRecordedTimeStampContext();
            if (recorded.queryCount + 2 > MaxTimeStampQueryCount)
            {
                RHI_LOG_ERROR(L"Timestamp query pool overflow", _Derived::Api);
                recorded.openScopes.push_back(std::numeric_limits<size_t>::max());
                return {};
            }

            const size_t index = recorded.timeStamps.size();
            TimeStamp stamp{};
            stamp.name = std::string(name);
            recorded.timeStamps.push_back(std::move(stamp));
            recorded.complete.push_back(false);
            recorded.openScopes.push_back(index);

            const size_t queryIndex = recorded.queryCount;
            recorded.queryCount += 2;
            return queryIndex;
        }

        std::optional<size_t> stopTimeStamp()
        {
            auto& recorded = getRecordedTimeStampContext();
            if (recorded.openScopes.empty())
            {
                RHI_LOG_ERROR(L"No open timestamp scope", _Derived::Api);
                return {};
            }

            const size_t index = recorded.openScopes.back();
            recorded.openScopes.pop_back();
            if (index == std::numeric_limits<size_t>::max())
                return {};

            recorded.complete[index] = true;
            return index * 2 + 1;
        }

        _CommandList& getCommandList()
        {
            return m_cmdList;
        }

        const _CommandList& getCommandList() const
        {
            return m_cmdList;
        }

        TimeStampContext& getRecordedTimeStampContext()
        {
            return m_recorded[this->getRHI().getCurrentFrameSlot()];
        }

        std::array<TimeStampContext, MaxFramesInFlight> m_recorded;
        std::array<std::vector<TimeStamp>, MaxFramesInFlight> m_collectedTimeStamps;

    private:
        _CommandList& m_cmdList;
    };
} // namespace TiRHI::Private

#endif // TITANIUM_PRIVATE_BASE_TIME_STAMP_MANAGER_H
