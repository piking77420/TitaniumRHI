#ifndef TITANIUM_TIME_STAMP_SCOPE_H
#define TITANIUM_TIME_STAMP_SCOPE_H

#include <Titanium/API.hpp>
#include <span>
#include <string_view>
#include <Titanium/TitaniumHeader.hpp>

namespace TiRHI
{
    class TITANIUM_API TimeStampScope
    {
    public:
        TimeStampScope(CommandList& commandList, std::string_view name);
        ~TimeStampScope();

    private:
        CommandList& m_commandList;
    };

} // amespace TiRHI

#endif // TITANIUM_TIME_STAMP_SCOPE_H
