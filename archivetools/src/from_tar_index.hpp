/**
 * @file from_tar_index.hpp
 * @brief Obsługa alternatywnego (awaryjnego) katalogu dla plików indeksu TAR.
 * Created by borkowsk on 29.11.26.
 * @authors GEMINI and W. Borkowski
 */

#pragma once

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <unistd.h>

namespace from_tar_index {

    namespace fs = std::filesystem;

    struct AltIndexConfig {
        bool enabled = false;
        fs::path alt_dir = "/tmp";
    };

/// Stabilny 64-bitowy hasz FNV-1a dla pełnej ścieżki.
    inline std::uint64_t fnv1a_64(const std::string& s) {
        std::uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : s) {
            h ^= static_cast<std::uint64_t>(c);
            h *= 1099511628211ULL;
        }
        return h;
    }

    inline std::string to_hex64(std::uint64_t v) {
        std::ostringstream oss;
        oss << std::hex << std::setfill('0') << std::setw(16) << v;
        return oss.str();
    }

/// Buduje deterministyczną ścieżkę pliku indeksu w katalogu awaryjnym `alt_dir`
/// na podstawie docelowej ścieżki `target_index_path`.
    inline fs::path make_alt_index_path(const fs::path& target_index_path, const fs::path& alt_dir) {
        std::error_code ec;
        fs::path norm = fs::weakly_canonical(target_index_path, ec);
        if (ec) {
            norm = fs::absolute(target_index_path, ec);
        }

        const std::string digest = to_hex64(fnv1a_64(norm.string()));
        const std::string base_name = target_index_path.filename().string();
        fs::path dir = alt_dir.empty() ? fs::path("/tmp") : alt_dir;

        return dir / (digest + "_" + base_name);
    }

/// Sprawdza, czy katalog istnieje i bieżący użytkownik ma w nim prawo wejścia i zapisu.
    inline bool is_dir_writable(const fs::path& dir) {
        if (dir.empty()) {
            return false;
        }
        std::error_code ec;
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
            return false;
        }
#if defined(__unix__) || defined(__APPLE__)
        return (::access(dir.c_str(), W_OK | X_OK) == 0);
#else
        return true;
#endif
    }

} // namespace from_tar_index
