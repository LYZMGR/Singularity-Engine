#include <singularity/diagnostics.hpp>

#include <Windows.h>
#include <format>
#include <iostream>
#include <stdexcept>

namespace singularity {

std::string utf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = static_cast<int>(text.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    std::string result(bytes, '\0');
    if (!bytes || !WideCharToMultiByte(CP_UTF8, 0, text.data(), size, result.data(), bytes, nullptr, nullptr)) {
        throw std::runtime_error("WideCharToMultiByte failed");
    }
    return result;
}

void checkHr(long result, std::string_view operation) {
    if (FAILED(result)) {
        wchar_t buffer[512]{};
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, result, 0, buffer, 512, nullptr);
        std::string reason = utf8(buffer);
        reason.erase(reason.find_last_not_of("\r\n ") + 1);
        throw std::runtime_error(std::format("{} failed (0x{:08X}) {}",
                                             operation, static_cast<unsigned long>(result), reason));
    }
}

void Log::open(const std::filesystem::path& path) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    if (!error) {
        file_.open(path, std::ios::binary | std::ios::trunc);
    }
    if (error || !file_) {
        throw std::runtime_error("Cannot open log " + utf8(path.native()));
    }
}

void Log::write(std::string_view message) {
    std::cout << message << std::endl;
    if (file_.is_open()) {
        file_ << message << std::endl;
    }
}

} // namespace singularity
