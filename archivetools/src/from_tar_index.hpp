/**
 * @file from_tar_index.hpp
 * @brief Obsługa alternatywnego (awaryjnego) katalogu dla plików indeksu TAR.
 * Created by borkowsk on 29.11.26.
 * @authors GEMINI AI and W. Borkowski
 * @date 2026-12-06 (last modification)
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

    /// ...
    struct AltIndexConfig {
        bool enabled = false; //!< ???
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

// /// Buduje deterministyczną ścieżkę pliku indeksu w katalogu awaryjnym `alt_dir`
// /// na podstawie docelowej ścieżki `target_index_path`.
//    inline fs::path make_alt_index_path(const fs::path& target_index_path, const fs::path& alt_dir) {
//        std::error_code ec;
//        fs::path norm = fs::weakly_canonical(target_index_path, ec);
//        if (ec) {
//            norm = fs::absolute(target_index_path, ec);
//        }
//
//        const std::string digest = to_hex64(fnv1a_64(norm.string()));
//        const std::string base_name = target_index_path.filename().string();
//        fs::path dir = alt_dir.empty() ? fs::path("/tmp") : alt_dir;
//
//        return dir / (digest + "_" + base_name);
//    }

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

/** @brief Minimalny wymagany zapas wolnego miejsca na dysku (100 MiB).
 *  @details Dodajemy pomocnicze funkcje do wykrywania .tar.gz / .tgz, wyznaczania docelowej nazwy .tar,
 *  sprawdzania wolnego miejsca ($\ge 100\text{ MB}$) oraz budowania unikalnej ścieżki w katalogu awaryjnym.
 *  */
    inline constexpr std::uint64_t kMinFreeBytesForUnpack = 100ULL * 1024ULL * 1024ULL;

/// Zwraca ujednoliconą pełną ścieżkę (na potrzeby stabilnego haszowania).
    inline std::string canonical_like_string(const fs::path& p) {
        std::error_code ec;
        fs::path norm = fs::weakly_canonical(p, ec);
        if (ec) {
            norm = fs::absolute(p, ec);
        }
        return norm.string();
    }

/// Buduje deterministyczną nazwę pliku w katalogu awaryjnym `alt_dir`...
/// Dla podanej ścieżki źródłowej `source_path`.
/// I dla pożądanej nazwy końcowej `leaf_name`.
    inline fs::path make_alt_path_for_source(const fs::path& source_path,
                                             const fs::path& alt_dir,
                                             const std::string& leaf_name) {
        const std::string digest = to_hex64(fnv1a_64(canonical_like_string(source_path)));
        fs::path dir = alt_dir.empty() ? fs::path("/tmp") : alt_dir;
        return dir / (digest + "_" + leaf_name);
    }

/// Buduje deterministyczną ścieżkę pliku indeksu w katalogu awaryjnym `alt_dir`...
/// Na podstawie docelowej ścieżki `target_index_path`.
    inline fs::path make_alt_index_path(const fs::path& target_index_path, const fs::path& alt_dir) {
        return make_alt_path_for_source(target_index_path, alt_dir,
                                        target_index_path.filename().string());
    }

/// Sprawdza, czy katalog istnieje i ma co najmniej `min_free_bytes` dostępnego miejsca.
    inline bool has_enough_free_space(const fs::path& dir,
                                      std::uint64_t min_free_bytes = kMinFreeBytesForUnpack) {
        if (dir.empty()) {
            return false;
        }
        std::error_code ec;
        fs::space_info si = fs::space(dir, ec);
        if (ec) {
            return false;
        }
        return si.available >= min_free_bytes;
    }

/// Sprawdza, czy ścieżka wskazuje na archiwum .tar.gz lub .tgz, i wyznacza domyślną ścieżkę rozpakowanego pliku .tar obok niego.
    inline bool is_tar_gz_path(const fs::path& archive_path, fs::path& local_tar_out) {
        const std::string s = archive_path.string();
        constexpr const char* kTarGz = ".tar.gz";
        constexpr const char* kTgz = ".tgz";

        if (s.size() >= std::strlen(kTarGz) &&
            s.compare(s.size() - std::strlen(kTarGz), std::strlen(kTarGz), kTarGz) == 0) {
            local_tar_out = fs::path(s.substr(0, s.size() - std::strlen(kTarGz)) + ".tar");
            return true;
        }

        if (s.size() >= std::strlen(kTgz) &&
            s.compare(s.size() - std::strlen(kTgz), std::strlen(kTgz), kTgz) == 0) {
            local_tar_out = fs::path(s.substr(0, s.size() - std::strlen(kTgz)) + ".tar");
            return true;
        }

        return false;
    }

} // namespace from_tar_index
