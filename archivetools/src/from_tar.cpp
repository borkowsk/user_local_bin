/**
 * @file from_tar.cpp
 * @brief Implementacja funkcji budujących, wczytujących, prezentujących i wykorzystujących indeks TAR.
 * Created by borkowsk on 28.11.26.
 * @authors GEMINI AI and W. Borkowski
 * @date 2026-12-06 (last modifications)
 * @details
 * Zaktualizowana implementacja:
 * Wersja obsługująca różne warianty kodowania nagłówków w plikach tar:
 * - puste/zerowe/spacyjne pola ósemkowe (mtime = 0, gdy brak daty),
 * - kodowanie binarne typu GNU base-256 (0 × 80 dla dodatnich/zerowych oraz 0xFF dla ujemnych wartości mtime i size),
 * - nadpisanie nazwy z rekordu GNU 'L' (././@LongLink) oraz podstawowych atrybutów PAX 'x' (path, size, mtime),
 *   nadal "bajt w bajt", bez przekodowywania znaków,
 * - awaryjny zapis i odczyt indeksu w katalogu alternatywnym (from_tar_index),
 * - rozpakowywanie .tar.gz / .tgz do pliku .tar obok lub w katalogu awaryjnym (przy >= 100 MB wolnego miejsca).
 */

#include "from_tar.hpp"
#include "hash_forge.hpp"
#include "term_colors.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>

namespace fs = std::filesystem;

namespace archivetools {

    namespace {

/** @brief Rozmiar pojedynczego bloku w formacie TAR w bajtach. */
        constexpr std::size_t kBlockSize = 512;

/** @brief Sygnatura pliku binarnego indeksu (wersja 02 z polem mtime). */
        constexpr char kIndexMagic[8] = {'F', 'T', 'I', 'D', 'X', '0', '2', '\0'};

/**
 * @brief Nadpisania metadanych pochodzących z nagłówka PAX ('x') dla kolejnego wpisu.
 */
        struct PaxOverrides {
            bool has_path = false;
            std::string path;
            bool has_size = false;
            uint64_t size = 0;
            bool has_mtime = false;
            int64_t mtime = 0;
        };

/**
 * @brief Dekompresuje plik `.gz` (`gzip -dc`) bezpośrednio do `target_tar`
 *        z użyciem pliku tymczasowego i `fs::rename`.
 */
        void decompress_gz_to_tar_atomic(const fs::path& gz_path,
                                         const fs::path& target_tar,
                                         const std::string& unique_suffix) {
            if (target_tar.has_parent_path()) {
                std::error_code ec;
                fs::create_directories(target_tar.parent_path(), ec);
            }

            const fs::path tmp_tar = target_tar.string() + ".tmp" + unique_suffix;

            // Generowanie unikalnej nazwy pliku błędów dla tej konkretnej instancji programu
            fs::path error_log_path = make_uniq_name("from_tar_err_","txt");

            const std::string cmd = "gzip -dc -- " + shell_quote(gz_path.string()) + " 2> " + shell_quote(error_log_path);
            errno = 0;
            FILE* pipe = ::popen(cmd.c_str(), "r");
            if (pipe == nullptr) {
                const int err = errno;
                throw std::runtime_error("Nie można uruchomić gzip dla '" +
                                         gz_path.string() + "' [" + std::strerror(err) + "]");
            }

            errno = 0;
            std::ofstream out_tar(tmp_tar, std::ios::binary | std::ios::trunc);
            if (!out_tar) {
                const int err = errno;
                ::pclose(pipe);
                throw std::runtime_error("Nie można utworzyć tymczasowego pliku .tar: '" +
                                         tmp_tar.string() + "' [" + std::strerror(err) + "]");
            }

            constexpr std::size_t kBufSize = 65536;
            char buf[kBufSize];
            std::size_t n_read = 0;
            while ((n_read = std::fread(buf, 1, kBufSize, pipe)) > 0) {
                out_tar.write(buf, static_cast<std::streamsize>(n_read));
                if (!out_tar) {
                    const int err = errno;
                    out_tar.close();
                    ::pclose(pipe);
                    std::error_code ec;
                    fs::remove(tmp_tar, ec);
                    throw std::runtime_error("Błąd zapisu rozpakowanego .tar: '" +
                                             tmp_tar.string() + "' [" + std::strerror(err) + "]");
                }
            }

            const int file_error_flag = std::ferror(pipe);
            const int status = ::pclose(pipe);
            out_tar.close();

            if (file_error_flag != 0 || status != 0)
            {
                std::string errors;
                if(fs::exists(error_log_path) && fs::file_size(error_log_path) > 0)
                {
                    std::ifstream err_in(error_log_path);
                    errors.assign(std::istreambuf_iterator<char>(err_in),
                                  std::istreambuf_iterator<char>());
                    err_in.close();
                }

                if(errors.find("unexpected end of file") != std::string::npos)
                {
                    std::cerr<<COLOR.WR<<"Ignorowalny błąd dekompresji archiwum '"
                             <<COLOR._2<<gz_path.string()
                             <<COLOR._1<<" ["<<errors<<']'<<COLOR.NR<<std::endl;
                    //Tym razem nie kończymy awaryjnie.
                }
                else
                { //Inne możliwe błędy
                    std::error_code ec;
                    fs::remove(error_log_path, ec); //`ec` ignorujemy, bo ten plik i tak w tempie i mało ważny.
                    fs::remove(tmp_tar, ec);

                    throw std::runtime_error("Błąd dekompresji gzip dla archiwum: '" + gz_path.string()
                                             + "' Raport:" + errors
                    );
                }
            }

            std::error_code ec;
            fs::remove(error_log_path,ec); //`ec` ignorujemy, bo ten plik i tak w tempie i mało ważny.

            fs::rename(tmp_tar, target_tar, ec);
            if (ec) {
                fs::remove(tmp_tar, ec);
                throw std::runtime_error("Nie można przenieść rozpakowanego pliku do '" +
                                         target_tar.string() + "' [" + ec.message() + "]");
            }
        }

/**
 * @brief Sprawdza, czy blok 512 bajtów składa się wyłącznie z zer.
 */
        bool is_zero_block(const char* block) {
            for (std::size_t i = 0; i < kBlockSize; ++i) {
                if (block[i] != '\0') {
                    return false;
                }
            }
            return true;
        }

/**
 * @brief Wyciąga ciąg bajtów zakończony znakiem NUL lub ograniczony maksymalną długością.
 */
        std::string extract_c_string(const char* buf, std::size_t max_len) {
            std::size_t len = 0;
            while (len < max_len && buf[len] != '\0') {
                ++len;
            }
            return {buf, len};
        }

/**
 * @brief Parsuje pole liczbowe TAR (ósemkowe lub binarne GNU base-256) jako wartość ze znakiem.
 */
        int64_t parse_tar_signed_i64(const char* buf, std::size_t len) {
            if (len == 0) {
                return 0;
            }

            const auto first = static_cast<unsigned char>(buf[0]);

            if ((first & 0x80U) != 0U) {
                if (first == 0xFFU) {
                    uint64_t mag = 0;
                    for (std::size_t i = 0; i < len; ++i) {
                        auto inv = static_cast<unsigned char>(~static_cast<unsigned char>(buf[i]));
                        mag = (mag << 8) | static_cast<uint64_t>(inv);
                    }
                    mag += 1ULL;
                    if (mag >= static_cast<uint64_t>(INT64_MAX)) {
                        return INT64_MIN;
                    }
                    return -static_cast<int64_t>(mag);
                }

                auto val = static_cast<uint64_t>(first & 0x7FU);
                for (std::size_t i = 1; i < len; ++i) {
                    val = (val << 8) | static_cast<uint64_t>(static_cast<unsigned char>(buf[i]));
                }
                if (val > static_cast<uint64_t>(INT64_MAX)) {
                    return INT64_MAX;
                }
                return static_cast<int64_t>(val);
            }

            std::string s;
            s.reserve(len);
            for (std::size_t i = 0; i < len; ++i) {
                auto c = static_cast<unsigned char>(buf[i]);
                if (c == '\0') {
                    break;
                }
                if (std::isspace(c)) {
                    continue;
                }
                s.push_back(static_cast<char>(c));
            }
            if (s.empty()) {
                return 0;
            }

            char* end_ptr = nullptr;
            unsigned long long val = std::strtoull(s.c_str(), &end_ptr, 8);
            if (end_ptr == s.c_str()) {
                return 0;
            }
            if (val > static_cast<uint64_t>(INT64_MAX)) {
                return INT64_MAX;
            }
            return static_cast<int64_t>(val);
        }

/**
 * @brief Parsuje pole liczbowe TAR jako wartość bez znaku.
 */
        uint64_t parse_tar_u64(const char* buf, std::size_t len) {
            int64_t v = parse_tar_signed_i64(buf, len);
            return (v > 0) ? static_cast<uint64_t>(v) : 0ULL;
        }

/**
 * @brief Zaokrągla liczbę bajtów w górę do wielokrotności bloku TAR (512 B).
 */
        uint64_t align_to_block(uint64_t bytes) {
            uint64_t rem = bytes % kBlockSize;
            if (rem == 0) {
                return bytes;
            }
            return bytes + (kBlockSize - rem);
        }

/**
 * @brief Usuwa wiodący prefiks "./" ze ścieżki, jeśli występuje.
 */
        std::string strip_dot_slash(const std::string& p) {
            if (p.rfind("./", 0) == 0) {
                return p.substr(2);
            }
            return p;
        }

/**
 * @brief Odczytuje surowe bajty danych wpisu o zadanym rozmiarze z bieżącej pozycji strumienia.
 */
        std::string read_raw_payload(std::ifstream& in, uint64_t size) {
            if (size > static_cast<uint64_t>(16ULL * 1024ULL * 1024ULL)) {
                throw std::runtime_error("Zbyt duży blok metadanych nagłówka rozszerzonego TAR.");
            }
            std::string out(static_cast<std::size_t>(size), '\0');
            if (size > 0) {
                in.read(out.data(), static_cast<std::streamsize>(size));
                if (static_cast<uint64_t>(in.gcount()) != size) {
                    throw std::runtime_error("Niepełny blok danych nagłówka rozszerzonego TAR.");
                }
            }
            uint64_t padded = align_to_block(size);
            uint64_t pad_bytes = padded - size;
            if (pad_bytes > 0) {
                in.seekg(static_cast<std::streamoff>(pad_bytes), std::ios::cur);
                if (!in) {
                    throw std::runtime_error("Błąd przewijania dopełnienia po nagłówku rozszerzonym TAR.");
                }
            }
            return out;
        }

/**
 * @brief Parsuje rekordy formatu PAX ("<len> <key>=<value>\n") i aktualizuje nadpisania.
 */
        void parse_pax_records(const std::string& payload, PaxOverrides& pax) {
            std::size_t pos = 0;
            while (pos < payload.size()) {
                std::size_t space_pos = payload.find(' ', pos);
                if (space_pos == std::string::npos) {
                    break;
                }
                std::size_t rec_len = static_cast<std::size_t>(
                        std::strtoull(payload.substr(pos, space_pos - pos).c_str(), nullptr, 10));
                if (rec_len == 0 || pos + rec_len > payload.size()) {
                    break;
                }

                std::string rec = payload.substr(space_pos + 1, rec_len - (space_pos - pos) - 1);
                if (!rec.empty() && rec.back() == '\n') {
                    rec.pop_back();
                }

                std::size_t eq_pos = rec.find('=');
                if (eq_pos != std::string::npos) {
                    std::string key = rec.substr(0, eq_pos);
                    std::string val = rec.substr(eq_pos + 1);
                    if (key == "path") {
                        pax.has_path = true;
                        pax.path = std::move(val);
                    } else if (key == "size") {
                        pax.has_size = true;
                        pax.size = static_cast<uint64_t>(std::strtoull(val.c_str(), nullptr, 10));
                    } else if (key == "mtime") {
                        pax.has_mtime = true;
                        pax.mtime = static_cast<int64_t>(std::strtoll(val.c_str(), nullptr, 10));
                    }
                }
                pos += rec_len;
            }
        }

/**
 * @brief Formatuje znacznik czasu Unix (mtime) do postaci @c YYYY-MM-DD HH:MM:SS.
 */
        std::string format_mtime_readable(int64_t mtime) {
            if (mtime == 0) {
                return "brak/1970-01-01 00:00:00";
            }
            auto t = static_cast<std::time_t>(mtime);
            std::tm tm_buf{};
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS) || defined(__unix__) || defined(__APPLE__)
            if (localtime_r(&t, &tm_buf) == nullptr) {
                return "mtime=" + std::to_string(mtime);
            }
#else
            std::tm* tmp = std::localtime(&t);
            if (tmp == nullptr) {
                return "mtime=" + std::to_string(mtime);
            }
            tm_buf = *tmp;
#endif
            std::ostringstream oss;
            oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
            return oss.str();
        }

/**
 * @brief Zapisuje dane binarne indeksu do pliku docelowego z użyciem pliku tymczasowego i rename.
 */
        void write_index_file_atomic(const fs::path& target_index,
                                     const std::string& unique_suffix,
                                     const std::vector<TarIndexEntry>& entries) {
            fs::path tmp_path = target_index.string() + ".tmp" + unique_suffix;

            errno = 0;
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                const int err = errno;
                throw std::runtime_error("Nie można utworzyć pliku indeksu: " +
                                         tmp_path.string() + " [" + std::strerror(err) + "]");
            }

            out.write(kIndexMagic, sizeof(kIndexMagic));
            auto count = static_cast<uint64_t>(entries.size());
            out.write(reinterpret_cast<const char*>(&count), sizeof(count));

            for (const auto& e : entries) {
                out.write(reinterpret_cast<const char*>(&e.data_offset), sizeof(e.data_offset));
                out.write(reinterpret_cast<const char*>(&e.size), sizeof(e.size));
                out.write(reinterpret_cast<const char*>(&e.mtime), sizeof(e.mtime));
                auto path_len = static_cast<uint32_t>(e.path.size());
                out.write(reinterpret_cast<const char*>(&path_len), sizeof(path_len));
                out.write(e.path.data(), static_cast<std::streamsize>(path_len));
            }

            if (!out) {
                const int err = errno;
                out.close();
                std::error_code ec;
                fs::remove(tmp_path, ec);
                throw std::runtime_error("Błąd zapisu pliku indeksu: " +
                                         tmp_path.string() + " [" + std::strerror(err) + "]");
            }
            out.close();

            std::error_code ec;
            fs::rename(tmp_path, target_index, ec);
            if (ec) {
                fs::remove(tmp_path, ec);
                throw std::runtime_error("Nie można zapisać indeksu docelowego: " +
                                         target_index.string() + " [" + ec.message() + "]");
            }
        }

        std::string pad_header_underscore(const std::string& label, std::size_t width) {
            if (label.size() >= width) {
                return label;
            }
            return label + std::string(width - label.size(), '_');
        }

    } // namespace

    std::string prepare_tar_archive(const std::string& archive_path,
                                    const from_tar_index::AltIndexConfig& alt_cfg) {
        const fs::path src(archive_path);
        fs::path local_tar;
        if (!from_tar_index::is_tar_gz_path(src, local_tar)) {
            return archive_path;
        }

        const fs::path parent_dir = local_tar.parent_path().empty()
                                    ? fs::path(".")
                                    : local_tar.parent_path();

        std::error_code ec;
        const bool local_tar_exists = fs::exists(local_tar, ec) &&
                                      fs::is_regular_file(local_tar, ec) &&
                                      fs::file_size(local_tar, ec) > 0;
        const bool local_writable = from_tar_index::is_dir_writable(parent_dir);
        const bool local_has_space = from_tar_index::has_enough_free_space(parent_dir);

        const fs::path alt_dir = alt_cfg.alt_dir.empty() ? fs::path("/tmp") : alt_cfg.alt_dir;
        const fs::path alt_tar = from_tar_index::make_alt_path_for_source(
                src, alt_dir, local_tar.filename().string());
        const bool alt_tar_exists = alt_cfg.enabled &&
                                    fs::exists(alt_tar, ec) &&
                                    fs::is_regular_file(alt_tar, ec) &&
                                    fs::file_size(alt_tar, ec) > 0;

        // Jeśli katalog obok nie ma praw zapisu i włączono katalog awaryjny,
        // użyj istniejącego .tar w katalogu awaryjnym (jeśli już rozpakowany).
        if (alt_cfg.enabled && !local_writable && alt_tar_exists) {
            return alt_tar.string();
        }

        // Jeśli lokalny .tar już istnieje, używamy go od razu.
        if (local_tar_exists) {
            return local_tar.string();
        }

        // Próba rozpakowania obok archiwum (wymagane prawa zapisu i >= 100 MB wolnego miejsca).
        if (local_writable && local_has_space) {
            try {
                std::cerr <<COLOR.WR<< "Rozpakowuję " <<COLOR._2<< src.string()
                          <<COLOR.WR<< " -> " <<COLOR._1<< local_tar.string()
                          <<COLOR.NR <<std::endl;
                decompress_gz_to_tar_atomic(src, local_tar, "");
                return local_tar.string();
            } catch (const std::runtime_error& ex) {
                if (!alt_cfg.enabled) {
                    throw;
                }
                std::cerr <<COLOR.ER<< "Wyjątek!: "
                          <<COLOR._1<<'['<< ex.what()<<']'
                          <<COLOR.ER<< " Przechodzę do katalogu awaryjnego."
                          <<COLOR.NR <<std::endl;
            }
        } else if (!alt_cfg.enabled) {
            if (!local_writable) {
                throw std::runtime_error("Brak praw zapisu przy rozpakowaniu '" +
                                         local_tar.string() +
                                         "' [użyj --altd lub --altd=<katalog>]");
            }
            throw std::runtime_error("Za mało wolnego miejsca (< 100 MB) w katalogu '" +
                                     parent_dir.string() +
                                     "' do rozpakowania '" + local_tar.string() +
                                     "' [użyj --altd lub --altd=<katalog>]");
        }

        if (!alt_cfg.enabled) {
            throw std::runtime_error("Nie można rozpakować archiwum: " + archive_path);
        }

        if (alt_tar_exists) {
            return alt_tar.string();
        }

        fs::create_directories(alt_dir, ec);
        if (!from_tar_index::is_dir_writable(alt_dir)) {
            throw std::runtime_error("Katalog awaryjny '" + alt_dir.string() +
                                     "' nie jest dostępny do zapisu dla rozpakowanego .tar");
        }

#if defined(__unix__) || defined(__APPLE__)
        const std::string suffix = "." + std::to_string(::getpid());
#else
        const std::string suffix = ".alt";
#endif
        std::cerr <<COLOR.WR<< "Rozpakowuję awaryjnie "
                  <<COLOR._2<< src.string()
                  <<COLOR.WR<< " -> " <<COLOR._1<< alt_tar.string() << COLOR.NR <<std::endl;
        decompress_gz_to_tar_atomic(src, alt_tar, suffix);
        return alt_tar.string();
    }

    std::string default_tar_index_path(const std::string& tar_path) {
        return tar_path + ".fidx";
    }

    bool locate_tar_index(const std::string& index_path,
                          const from_tar_index::AltIndexConfig& alt_cfg,
                          std::string& out_path) {
        const fs::path local_p(index_path);
        const fs::path parent_dir = local_p.parent_path().empty()
                                    ? fs::path(".")
                                    : local_p.parent_path();

        std::error_code ec;
        const bool local_exists = fs::exists(local_p, ec) && fs::is_regular_file(local_p, ec);
        const bool local_writable = from_tar_index::is_dir_writable(parent_dir);

        const fs::path alt_p = alt_cfg.enabled
                               ? from_tar_index::make_alt_index_path(local_p, alt_cfg.alt_dir)
                               : fs::path{};
        const bool alt_exists = alt_cfg.enabled &&
                                fs::exists(alt_p, ec) && fs::is_regular_file(alt_p, ec);

        if (alt_cfg.enabled && !local_writable && alt_exists) {
            out_path = alt_p.string();
            return true;
        }

        if (local_exists) {
            out_path = local_p.string();
            return true;
        }

        if (alt_exists) {
            out_path = alt_p.string();
            return true;
        }

        return false;
    }

    std::vector<TarIndexEntry> build_and_save_tar_index(
            const std::string& tar_path,
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg,
            std::string* saved_index_path) {
        errno = 0;
        std::ifstream in(tar_path, std::ios::binary);
        if (!in) {
            const int err = errno;
            throw std::runtime_error("Nie można otworzyć archiwum tar: " +
                                     tar_path + " [" + std::strerror(err) + "]");
        }

        std::vector<TarIndexEntry> entries;
        char header[kBlockSize];
        int zero_blocks = 0;

        bool has_gnu_long_name = false;
        std::string gnu_long_name;
        PaxOverrides pax;

        while (true) {
            in.read(header, kBlockSize);
            std::streamsize got = in.gcount();
            if (got == 0) {
                break;
            }
            if (got < static_cast<std::streamsize>(kBlockSize)) {
                throw std::runtime_error("Niepełny blok nagłówka w pliku tar: " + tar_path);
            }

            if (is_zero_block(header)) {
                ++zero_blocks;
                if (zero_blocks >= 2) {
                    break;
                }
                continue;
            }
            zero_blocks = 0;

            char typeflag = header[156];
            uint64_t raw_size = parse_tar_u64(header + 124, 12);
            int64_t raw_mtime = parse_tar_signed_i64(header + 136, 12);

            if (typeflag == 'L') {
                std::string payload = read_raw_payload(in, raw_size);
                while (!payload.empty() && payload.back() == '\0') {
                    payload.pop_back();
                }
                gnu_long_name = std::move(payload);
                has_gnu_long_name = true;
                continue;
            }

            if (typeflag == 'x') {
                std::string payload = read_raw_payload(in, raw_size);
                parse_pax_records(payload, pax);
                continue;
            }

            if (typeflag == 'g') {
                uint64_t skip_bytes = align_to_block(raw_size);
                in.seekg(static_cast<std::streamoff>(skip_bytes), std::ios::cur);
                if (!in) {
                    throw std::runtime_error("Błąd przewijania globalnego nagłówka PAX w: " + tar_path);
                }
                continue;
            }

            std::string name;
            if (has_gnu_long_name) {
                name = std::move(gnu_long_name);
                gnu_long_name.clear();
                has_gnu_long_name = false;
            } else {
                name = extract_c_string(header, 100);
                if (std::string(header + 257, 5) == "ustar") {
                    std::string prefix = extract_c_string(header + 345, 155);
                    if (!prefix.empty()) {
                        name = prefix; name += "/"; name += name;
                    }
                }
            }

            if (pax.has_path) {
                name = std::move(pax.path);
            }
            uint64_t file_size = pax.has_size ? pax.size : raw_size;
            int64_t file_mtime = pax.has_mtime ? pax.mtime : raw_mtime;
            pax = PaxOverrides{};

            std::streampos data_pos = in.tellg();
            if (data_pos < 0) {
                throw std::runtime_error("Błąd odczytu pozycji danych w pliku tar: " + tar_path);
            }
            auto data_offset = static_cast<uint64_t>(data_pos);

            if ((typeflag == '0' || typeflag == '\0') && !name.empty()) {
                TarIndexEntry entry;
                entry.path = std::move(name);
                entry.data_offset = data_offset;
                entry.size = file_size;
                entry.mtime = file_mtime;
                entries.push_back(std::move(entry));
            }

            uint64_t skip_bytes = align_to_block(file_size);
            in.seekg(static_cast<std::streamoff>(data_offset + skip_bytes), std::ios::beg);
            if (!in) {
                auto err = errno;
                throw std::runtime_error( "Błąd przewijania archiwum tar podczas indeksowania: "
                                          + tar_path + " ["+ strerror(err) +"]" );
            }
        }
        const fs::path target_local(index_path);
        try {
            write_index_file_atomic(target_local, "", entries);
            if (saved_index_path != nullptr) {
                *saved_index_path = target_local.string();
            }
            return entries;
        } catch (const std::runtime_error& primary_err) {
            if (!alt_cfg.enabled) {
                throw std::runtime_error(
                        std::string(primary_err.what()) +
                        " [użyj --altd lub --altd=<katalog>, aby zapisać indeks w katalogu awaryjnym]");
            }

            const fs::path alt_dir = alt_cfg.alt_dir.empty() ? fs::path("/tmp") : alt_cfg.alt_dir;
            std::error_code ec;
            fs::create_directories(alt_dir, ec);
            if (!from_tar_index::is_dir_writable(alt_dir)) {
                throw std::runtime_error(
                        std::string(primary_err.what()) +
                        "; nie można użyć katalogu awaryjnego '" + alt_dir.string() +
                        "' (brak katalogu lub prawa zapisu)");
            }

            const fs::path alt_target = from_tar_index::make_alt_index_path(target_local, alt_dir);
#if defined(__unix__) || defined(__APPLE__)
            const std::string suffix = "." + std::to_string(::getpid());
#else
            const std::string suffix = ".alt";
#endif
            std::cerr <<COLOR.ER<< "WYJĄTEK: "
                      <<COLOR._1<<"["<< primary_err.what() <<"]"
                      <<COLOR.ER<< " -> zapisuję indeks awaryjnie w: "
                      <<COLOR._2<< alt_target <<COLOR.NR<<std::endl;

            write_index_file_atomic(alt_target, suffix, entries);
            if (saved_index_path != nullptr) {
                *saved_index_path = alt_target.string();
            }
            return entries;
        }
    }

    std::vector<TarIndexEntry> load_tar_index(
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg) {
        std::string resolved_path = index_path;
        locate_tar_index(index_path, alt_cfg, resolved_path);

        errno = 0;
        std::ifstream in(resolved_path, std::ios::binary);
        if (!in) {
            const int err = errno;
            throw std::runtime_error("Nie można otworzyć pliku indeksu: " +
                                     resolved_path + " [" + std::strerror(err) + "]");
        }

        char magic[sizeof(kIndexMagic)];
        in.read(magic, sizeof(magic));
        if (in.gcount() != static_cast<std::streamsize>(sizeof(magic)) ||
            std::string(magic, sizeof(magic)) != std::string(kIndexMagic, sizeof(kIndexMagic))) {
            throw std::runtime_error("Niepoprawny lub przestarzały nagłówek pliku indeksu: " + resolved_path);
        }

        uint64_t count = 0;
        in.read(reinterpret_cast<char*>(&count), sizeof(count));
        if (!in) {
            throw std::runtime_error("Uszkodzony plik indeksu (brak liczby wpisów): " + resolved_path);
        }

        std::vector<TarIndexEntry> entries;
        entries.reserve(static_cast<std::size_t>(std::min<uint64_t>(count, 1000000ULL)));

        for (uint64_t i = 0; i < count; ++i) {
            TarIndexEntry e;
            uint32_t path_len = 0;
            in.read(reinterpret_cast<char*>(&e.data_offset), sizeof(e.data_offset));
            in.read(reinterpret_cast<char*>(&e.size), sizeof(e.size));
            in.read(reinterpret_cast<char*>(&e.mtime), sizeof(e.mtime));
            in.read(reinterpret_cast<char*>(&path_len), sizeof(path_len));
            if (!in) {
                throw std::runtime_error("Uszkodzony wpis w pliku indeksu: " + resolved_path);
            }
            e.path.resize(path_len);
            if (path_len > 0) {
                in.read(e.path.data(), static_cast<std::streamsize>(path_len));
                if (!in) {
                    throw std::runtime_error("Uszkodzona ścieżka w pliku indeksu: " + resolved_path);
                }
            }
            entries.push_back(std::move(e));
        }

        return entries;
    }

    void print_tar_index_human_readable(const std::vector<TarIndexEntry>& entries,
                                        std::ostream& os) {
        std::size_t max_idx_len = std::to_string(entries.empty() ? 0 : entries.size() - 1).size();
        std::size_t max_off_len = 0;
        std::size_t max_sz_len  = 0;
        std::size_t max_mt_len  = 0;

        for (const auto& e : entries) {
            max_off_len = std::max(max_off_len, std::to_string(e.data_offset).size());
            max_sz_len  = std::max(max_sz_len,  std::to_string(e.size).size());
            max_mt_len  = std::max(max_mt_len,  std::to_string(e.mtime).size());
        }

        const std::size_t w_index = std::max<std::size_t>(5, max_idx_len);
        const std::size_t w_off   = std::max<std::size_t>(6, max_off_len);
        const std::size_t w_size  = std::max<std::size_t>(4, max_sz_len);
        const std::size_t w_mtime = std::max<std::size_t>(5, max_mt_len);
        constexpr std::size_t w_dt = 19; // "YYYY-MM-DD HH:MM:SS"

        os << pad_header_underscore("index", w_index)   << '\t'
           << pad_header_underscore("offset", w_off)    << '\t'
           << pad_header_underscore("size", w_size)     << '\t'
           << pad_header_underscore("mtime", w_mtime)   << '\t'
           << pad_header_underscore("datetime", w_dt)   << '\t'
           << "path-->\n";

        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            std::string dt_str = (e.mtime == 0) ? "-" : format_mtime_readable(e.mtime);

            os << std::setw(static_cast<int>(w_index)) << i             << '\t'
               << std::setw(static_cast<int>(w_off))   << e.data_offset << '\t'
               << std::setw(static_cast<int>(w_size))  << e.size        << '\t'
               << std::setw(static_cast<int>(w_mtime)) << e.mtime       << '\t'
               << std::setw(static_cast<int>(w_dt))    << dt_str        << '\t';

            os.write(e.path.data(), static_cast<std::streamsize>(e.path.size()));
            os << '\n';
        }

        if (!os) {
            throw std::runtime_error("Błąd zapisu zawartości indeksu na strumień wyjściowy.");
        }
    }

    const TarIndexEntry* find_tar_entry(const std::vector<TarIndexEntry>& entries,
                                        const std::string& requested_path)
    {
        //LITERALNIE
        for (const auto& e : entries) {
            if (e.path == requested_path
            ) {
                return &e;
            }
        }

        //Z POMINIĘCIEM WIODĄCEGO ZNAKU "/" czy ewentualnie "\"
        if(requested_path[0]=='/' || requested_path[0]=='\\' )
        {
            std::string no_slash = requested_path.substr(1);
            for (const auto& e : entries) {
                if (e.path == no_slash
                        ) {
                    return &e;
                }
            }
        }

        // Z POMINIĘCIEM PRZODUJĄCEJ SEKWENCJI "./"
        std::string norm_req = strip_dot_slash(requested_path);
        for (const auto& e : entries) {
            if (strip_dot_slash(e.path) == norm_req) {
                return &e;
            }
        }

        // BEZ SLASH-Y???
        if (norm_req.find('/') == std::string::npos) {
            for (const auto& e : entries) {
                std::string norm_entry = strip_dot_slash(e.path);
                auto slash_pos = norm_entry.rfind('/');
                std::string base = (slash_pos == std::string::npos) ? norm_entry : norm_entry.substr(slash_pos + 1);
                if (base == norm_req) {
                    return &e;
                }
            }
        }

        return nullptr;
    }

    void extract_tar_entry_to_stream(const std::string& tar_path,
                                     const TarIndexEntry& entry,
                                     std::ostream& os) {
        errno = 0;
        std::ifstream in(tar_path, std::ios::binary);
        if (!in) {
            const int err = errno;
            throw std::runtime_error("Nie można otworzyć archiwum tar: " +
                                     tar_path + " [" + std::strerror(err) + "]");
        }

        in.seekg(static_cast<std::streamoff>(entry.data_offset), std::ios::beg);
        if (!in) {
            throw std::runtime_error("Błąd seek na offset " + std::to_string(entry.data_offset) +
                                     " w pliku: " + tar_path);
        }

        constexpr std::size_t kBufSize = 65536;
        char buf[kBufSize];
        uint64_t remaining = entry.size;

        while (remaining > 0) {
            std::size_t to_read = static_cast<std::size_t>(
                    std::min<uint64_t>(remaining, static_cast<uint64_t>(kBufSize)));
            in.read(buf, static_cast<std::streamsize>(to_read));
            std::streamsize got = in.gcount();
            if (got <= 0) {
                throw std::runtime_error("Nieoczekiwany koniec pliku podczas odczytu wpisu: " + entry.path);
            }
            os.write(buf, got);
            if (!os) {
                throw std::runtime_error("Błąd zapisu danych wydobytego pliku.");
            }
            remaining -= static_cast<uint64_t>(got);
        }
    }

    void extract_tar_entry_to_file(const std::string& tar_path,
                                   const TarIndexEntry& entry,
                                   const std::string& out_dir) {
        fs::path rel_path(strip_dot_slash(entry.path));
        if (rel_path.is_absolute()) {
            rel_path = rel_path.relative_path();
        }

        fs::path target = out_dir.empty() ? rel_path : (fs::path(out_dir) / rel_path);

        if (target.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(target.parent_path(), ec);
            if (ec) {
                throw std::runtime_error("Nie można utworzyć katalogu docelowego: " +
                                         target.parent_path().string() + " [" + ec.message() + "]");
            }
        }

        errno = 0;
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out) {
            const int err = errno;
            throw std::runtime_error("Nie można utworzyć pliku wyjściowego: " +
                                     target.string() + " [" + std::strerror(err) + "]");
        }

        extract_tar_entry_to_stream(tar_path, entry, out);
    }

} // namespace archivetools

