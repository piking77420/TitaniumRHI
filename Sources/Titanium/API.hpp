#ifndef TITANIUM_API_HPP
#define TITANIUM_API_HPP

#if !defined(TITANIUM_SHARED)
#    define TITANIUM_API
#elif defined(_WIN32)
#    if defined(TitaniumRHI_EXPORTS)
#        define TITANIUM_API __declspec(dllexport)
#    else
#        define TITANIUM_API __declspec(dllimport)
#    endif
#elif defined(__GNUC__) || defined(__clang__)
#    define TITANIUM_API __attribute__((visibility("default")))
#else
#    define TITANIUM_API
#endif

#endif // TITANIUM_API_HPP
