#ifndef UTILS_LOGGER_H
#define UTILS_LOGGER_H

#include <memory>
#include <string>
#include <vector>
#include <spdlog/spdlog.h>
#include <spdlog/fmt/ostr.h>

namespace Engine {

class Logger {
public:
    struct LogEntry {
        spdlog::level::level_enum Level = spdlog::level::info;
        std::string Message;
    };

    static void Init();
    static void Shutdown();

    static void SetLevel(spdlog::level::level_enum level);
    static spdlog::level::level_enum GetLevel();

    static std::vector<LogEntry> GetRecentLogs();
    static uint64_t GetLogRevision();
    static void ClearLogs();

    static std::shared_ptr<spdlog::logger> GetCoreLogger();
    static std::shared_ptr<spdlog::logger> GetClientLogger();

    template<typename... Args>
    static void Trace(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->trace(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void Debug(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->debug(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void Info(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->info(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void Warn(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->warn(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void Error(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->error(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void Critical(spdlog::format_string_t<Args...> fmt, Args&&... args) {
        GetClientLogger()->critical(fmt, std::forward<Args>(args)...);
    }

private:
    static std::shared_ptr<spdlog::logger> s_CoreLogger;
    static std::shared_ptr<spdlog::logger> s_ClientLogger;
};

namespace Detail {

class ScopedFunctionTrace {
public:
    ScopedFunctionTrace(bool core, const char* funcName) noexcept
        : m_Core(core), m_FuncName(funcName) {
        if (auto logger = m_Core ? Logger::GetCoreLogger() : Logger::GetClientLogger()) {
            if (logger->should_log(spdlog::level::trace)) {
                logger->trace("[-> {}]", m_FuncName ? m_FuncName : "<unknown>");
            }
        }
    }

    ~ScopedFunctionTrace() {
        if (auto logger = m_Core ? Logger::GetCoreLogger() : Logger::GetClientLogger()) {
            if (logger->should_log(spdlog::level::trace)) {
                logger->trace("[<- {}]", m_FuncName ? m_FuncName : "<unknown>");
            }
        }
    }

    ScopedFunctionTrace(const ScopedFunctionTrace&) = delete;
    ScopedFunctionTrace& operator=(const ScopedFunctionTrace&) = delete;

private:
    bool m_Core = true;
    const char* m_FuncName = nullptr;
};

} // namespace Detail

} // namespace Engine

#if defined(_MSC_VER)
    #define ENGINE_LOG_FUNC_NAME __FUNCTION__
#else
    #define ENGINE_LOG_FUNC_NAME __func__
#endif

#define ENGINE_LOG_CONCAT_IMPL(a, b) a##b
#define ENGINE_LOG_CONCAT(a, b) ENGINE_LOG_CONCAT_IMPL(a, b)

// Core Engine & Client Logging Macros (Strip TRACE & DEBUG in Release/NDEBUG builds)
#ifdef NDEBUG
    #define ENGINE_CORE_TRACE(...)        ((void)0)
    #define ENGINE_TRACE(...)             ((void)0)
    #define ENGINE_CORE_DEBUG(...)        ((void)0)
    #define ENGINE_DEBUG(...)             ((void)0)
    #define ENGINE_CORE_TRACE_FUNC()      ((void)0)
    #define ENGINE_TRACE_FUNC()           ((void)0)
    #define ENGINE_CORE_TRACE_SCOPE(name) ((void)0)
    #define ENGINE_TRACE_SCOPE(name)      ((void)0)
#else
    #define ENGINE_CORE_TRACE(...)        ::Engine::Logger::GetCoreLogger()->trace(__VA_ARGS__)
    #define ENGINE_TRACE(...)             ::Engine::Logger::GetClientLogger()->trace(__VA_ARGS__)
    #define ENGINE_CORE_DEBUG(...)        ::Engine::Logger::GetCoreLogger()->debug(__VA_ARGS__)
    #define ENGINE_DEBUG(...)             ::Engine::Logger::GetClientLogger()->debug(__VA_ARGS__)
    #define ENGINE_CORE_TRACE_FUNC() \
        ::Engine::Detail::ScopedFunctionTrace ENGINE_LOG_CONCAT(_engineCoreTrace_, __LINE__)(true, ENGINE_LOG_FUNC_NAME)
    #define ENGINE_TRACE_FUNC() \
        ::Engine::Detail::ScopedFunctionTrace ENGINE_LOG_CONCAT(_engineClientTrace_, __LINE__)(false, ENGINE_LOG_FUNC_NAME)
    #define ENGINE_CORE_TRACE_SCOPE(name) \
        ::Engine::Detail::ScopedFunctionTrace ENGINE_LOG_CONCAT(_engineCoreTrace_, __LINE__)(true, (name))
    #define ENGINE_TRACE_SCOPE(name) \
        ::Engine::Detail::ScopedFunctionTrace ENGINE_LOG_CONCAT(_engineClientTrace_, __LINE__)(false, (name))
#endif

#define ENGINE_CORE_INFO(...)     ::Engine::Logger::GetCoreLogger()->info(__VA_ARGS__)
#define ENGINE_CORE_WARN(...)     ::Engine::Logger::GetCoreLogger()->warn(__VA_ARGS__)
#define ENGINE_CORE_ERROR(...)    ::Engine::Logger::GetCoreLogger()->error(__VA_ARGS__)
#define ENGINE_CORE_CRITICAL(...) ::Engine::Logger::GetCoreLogger()->critical(__VA_ARGS__)

#define ENGINE_INFO(...)          ::Engine::Logger::GetClientLogger()->info(__VA_ARGS__)
#define ENGINE_WARN(...)          ::Engine::Logger::GetClientLogger()->warn(__VA_ARGS__)
#define ENGINE_ERROR(...)         ::Engine::Logger::GetClientLogger()->error(__VA_ARGS__)
#define ENGINE_CRITICAL(...)      ::Engine::Logger::GetClientLogger()->critical(__VA_ARGS__)

#endif // UTILS_LOGGER_H
