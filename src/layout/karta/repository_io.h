#pragma once

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>

#include <spdlog/spdlog.h>

namespace KartaLayoutState::RepositoryIO {

inline std::string runtime_base_dir() {
    if (const auto* xdgRuntime = std::getenv("XDG_RUNTIME_DIR"); xdgRuntime && xdgRuntime[0] != '\0')
        return xdgRuntime;
    return "/tmp";
}

inline std::string hyprland_instance_signature() {
    if (const auto* signature = std::getenv("HYPRLAND_INSTANCE_SIGNATURE"); signature && signature[0] != '\0')
        return signature;
    return "default";
}

inline bool write_all_checked(std::ostream& output, std::string_view content) {
    if (!output)
        return false;
    if (!content.empty())
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.flush();
    return static_cast<bool>(output);
}

inline bool atomic_write_file(const std::string& path, std::string_view content, const char* logPrefix = "repository_io") {
    namespace fs = std::filesystem;

    const char* prefix = (logPrefix && logPrefix[0] != '\0') ? logPrefix : "repository_io";
    const fs::path filePath(path);
    const auto directory = filePath.parent_path();
    if (!directory.empty()) {
        std::error_code ec;
        fs::create_directories(directory, ec);
        if (ec) {
            spdlog::warn("{}: failed to create directory path={} error={}", prefix, directory.string(), ec.message());
            return false;
        }
    }

    const auto tempPath = path + ".tmp";
    {
        std::ofstream output(tempPath, std::ios::binary | std::ios::trunc);
        if (!output.is_open()) {
            spdlog::warn("{}: failed to open temp file path={} errno={}", prefix, tempPath, errno);
            return false;
        }

        if (!write_all_checked(output, content)) {
            const int writeErrno = errno;
            output.close();
            std::error_code removeEc;
            fs::remove(tempPath, removeEc);
            spdlog::warn("{}: failed to write temp file path={} errno={}", prefix, tempPath, writeErrno);
            return false;
        }

        output.close();
        if (!output) {
            const int closeErrno = errno;
            std::error_code removeEc;
            fs::remove(tempPath, removeEc);
            spdlog::warn("{}: failed to close temp file path={} errno={}", prefix, tempPath, closeErrno);
            return false;
        }
    }

    std::error_code ec;
    fs::rename(tempPath, path, ec);
    if (ec) {
        spdlog::warn("{}: failed to replace path={} error={}", prefix, path, ec.message());
        std::error_code removeEc;
        fs::remove(tempPath, removeEc);
        return false;
    }

    return true;
}

} // namespace KartaLayoutState::RepositoryIO
