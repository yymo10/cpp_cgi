#ifndef YYMO10_CPP_CGI_LOG_H_INCLUDED
#define YYMO10_CPP_CGI_LOG_H_INCLUDED

#include <cstdio>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error,
    Critical
};

class Log {
    std::vector<std::string> emsg_;
    int status_;
    std::string path_;
    std::string filename_;
    std::string dateFormat_;
    LogLevel minimumLevel_;

    static const char* levelName(LogLevel level) {
        switch (level) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warning: return "WARNING";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Critical: return "CRITICAL";
        }
        return "UNKNOWN";
    }

    static std::string singleLine(const std::string& value) {
        std::string result(value);
        for (std::size_t i = 0; i < result.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(result[i]);
            if (c < 32 || c == 127) result[i] = ' ';
        }
        return result;
    }

    static std::string configuredFilePath(const std::string& path,
                                          const std::string& filename) {
        if (path.empty()) return filename;
        const char last = path[path.size() - 1];
        return path + ((last == '/' || last == '\\') ? "" : "/") + filename;
    }

    static void reportFailure() {
        std::fputs("Log write failed; request processing will continue.\n", stderr);
    }

    static bool writeRecord(const std::string& filePath,
                            const std::string& dateFormat,
                            LogLevel level,
                            int status,
                            const std::string& ipaddr,
                            const std::string& message) noexcept {
        try {
            const std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
            const std::time_t timestamp = std::chrono::system_clock::to_time_t(now);
            std::tm localTime;
#ifdef _WIN32
            if (localtime_s(&localTime, &timestamp) != 0) {
                reportFailure();
                return false;
            }
#else
            if (localtime_r(&timestamp, &localTime) == NULL) {
                reportFailure();
                return false;
            }
#endif

            std::ostringstream line;
            line << std::put_time(&localTime, dateFormat.c_str());
            if (!line) {
                reportFailure();
                return false;
            }
            line << " [" << levelName(level) << "; status: " << status
                 << "; IP Address: " << singleLine(ipaddr) << "] "
                 << singleLine(message) << '\n';

            std::ofstream logfile(filePath.c_str(), std::ios::out | std::ios::app);
            if (!logfile) {
                reportFailure();
                return false;
            }
            logfile << line.str();
            logfile.close();
            if (!logfile) {
                reportFailure();
                return false;
            }
            return true;
        } catch (...) {
            reportFailure();
            return false;
        }
    }

public:
    // Legacy constructor used with error_log(path, filename, date_format, ipaddr).
    Log(const std::vector<std::string>& errors, int status)
        : emsg_(errors), status_(status), minimumLevel_(LogLevel::Debug) {
    }

    // Configure a reusable logger. The destination directory must already exist
    // and be writable by the CGI process.
    Log(const std::string& path,
        const std::string& filename,
        LogLevel minimumLevel = LogLevel::Info,
        const std::string& dateFormat = "%Y-%m-%d %H:%M:%S")
        : status_(0), path_(path), filename_(filename), dateFormat_(dateFormat),
          minimumLevel_(minimumLevel) {
    }

    // Logging failures are reported to stderr and never propagated to the caller.
    bool log(LogLevel level,
             const std::string& message,
             int status = 0,
             const std::string& ipaddr = "") const noexcept {
        if (static_cast<int>(level) < static_cast<int>(minimumLevel_)) return true;
        try {
            return writeRecord(configuredFilePath(path_, filename_), dateFormat_,
                               level, status, ipaddr, message);
        } catch (...) {
            reportFailure();
            return false;
        }
    }

    /**
     * Backward-compatible error logger.
     * Appends all stored messages using the supplied path, filename and date format.
     */
    void error_log(const std::string& path,
                   const std::string& filename,
                   const std::string& dateFormat,
                   const std::string& ipaddr) const noexcept {
        try {
            for (std::size_t i = 0; i < emsg_.size(); ++i) {
                writeRecord(path + filename, dateFormat, LogLevel::Error,
                            status_, ipaddr, emsg_[i]);
            }
        } catch (...) {
            reportFailure();
        }
    }
};

#endif
