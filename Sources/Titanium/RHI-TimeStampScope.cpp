#include <Titanium/RHI-TimeStampScope.hpp>

namespace TiRHI
{
    TimeStampScope::TimeStampScope(CommandList& commandList, std::string_view name)
        : m_commandList(commandList)
    {
        m_commandList.beginTimeStamp(name);
    }

    TimeStampScope::~TimeStampScope()
    {
        m_commandList.endTimeStamp();
    }
} // amespace TiRHI
