#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace singularity {

std::string utf8(std::wstring_view text);
void checkHr(long result, std::string_view operation);

class Log {
public:
    void open(const std::filesystem::path& path);
    void write(std::string_view message);

private:
    std::ofstream file_;
};

} // namespace singularity
