/**
 * @file from_tar.cpp
 * @brief Implementacja funkcji budujących, wczytujących, prezentujących i wykorzystujących indeks TAR.
 * Created by borkowsk on 28.11.26.
 */

#include "from_tar.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

namespace archivetools {

    namespace {

/** @brief Rozmiar pojedynczego bloku w formacie TAR w bajtach. */
        constexpr std::size_t kBlockSize = 512;

/** @brief Sygnatura pliku binarnego indeksu (wersja 02 z polem mtime). */
        constexpr char kIndexMagic[8] = {'F', 'T', 'I', 'D', 'X', '0', '2', '\0'};

/**
 * @brief Sprawdza, czy blok 512 bajtów składa się wyłącznie z zer.
 * @param block Wskaźnik do bufora 512-bajtowego.
 * @return @c true, jeśli wszystkie bajty równe są @c '\0'.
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
 * @param buf Bufor wejściowy.
 * @param max_len Maksymalna liczba analizowanych bajtów.
 * @return Ciąg znaków skopiowany bajt w bajt bez przekodowywania.
 */
        std::string extract_c_string(const char* buf, std::size_t max_len) {
            std::size_t len = 0;
            while (len < max_len && buf[len] != '\0') {
                ++len;
            }
            return std::string(buf, len);
        }

/**
 * @brief Parsuje liczbę zapisaną ósemkowo w nagłówku TAR.
 * @param buf Bufor pola liczbowego nagłówka TAR.
 * @param len Długość pola w bajtach.
 * @return Odczytana wartość całkowita bez znaku lub @c 0 przy braku cyfr.
 */
        uint64_t parse_octal_u64(const char* buf, std::size_t len) {
            std::string s;
            s.reserve(len);
            for (std::size_t i = 0; i < len; ++i) {
                unsigned char c = static_cast<unsigned char>(buf[i]);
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
            return static_cast<uint64_t>(val);
        }

/**
 * @brief Zaokrągla liczbę bajtów w górę do wielokrotności bloku TAR (512 B).
 * @param bytes Liczba bajtów.
 * @return Liczba bajtów wyrównana do granicy 512 B.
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
 * @param p Ścieżka wejściowa.
 * @return Ścieżka bez początkowego "./".
 */
        std::string strip_dot_slash(const std::string& p) {
            if (p.rfind("./", 0) == 0) {
                return p.substr(2);
            }
            return p;
        }

/**
 * @brief Formatuje znacznik czasu Unix (mtime) do postaci @c YYYY-MM-DD HH:MM:SS.
 * @param mtime Znacznik czasu Unix w sekundach.
 * @return Sformatowana data i godzina lub tekst z wartością surową w razie błędu konwersji.
 */
        std::string format_mtime_readable(int64_t mtime) {
            std::time_t t = static_cast<std::time_t>(mtime);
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

    } // namespace

    std::string default_tar_index_path(const std::string& tar_path) {
        return tar_path + ".fidx";
    }

    std::vector<TarIndexEntry> build_and_save_tar_index(const std::string& tar_path,
                                                        const std::string& index_path) {
        std::ifstream in(tar_path, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Nie można otworzyć archiwum tar: " + tar_path);
        }

        std::vector<TarIndexEntry> entries;
        char header[kBlockSize];
        int zero_blocks = 0;

        while (true) {
            in.seekg(0, std::ios::cur);
            std::streampos cur_pos = in.tellg();
            if (cur_pos < 0) {
                throw std::runtime_error("Błąd odczytu pozycji w pliku tar: " + tar_path);
            }
            uint64_t header_offset = static_cast<uint64_t>(cur_pos);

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

            std::string name = extract_c_string(header, 100);
            if (std::string(header + 257, 5) == "ustar") {
                std::string prefix = extract_c_string(header + 345, 155);
                if (!prefix.empty()) {
                    name = prefix + "/" + name;
                }
            }

            char typeflag = header[156];
            uint64_t file_size = parse_octal_u64(header + 124, 12);
            int64_t file_mtime = static_cast<int64_t>(parse_octal_u64(header + 136, 12));
            uint64_t data_offset = header_offset + kBlockSize;

            if ((typeflag == '0' || typeflag == '\0') && !name.empty()) {
                TarIndexEntry entry;
                entry.path = name;
                entry.data_offset = data_offset;
                entry.size = file_size;
                entry.mtime = file_mtime;
                entries.push_back(std::move(entry));
            }

            uint64_t skip_bytes = align_to_block(file_size);
            in.seekg(static_cast<std::streamoff>(data_offset + skip_bytes), std::ios::beg);
            if (!in) {
                throw std::runtime_error("Błąd przewijania archiwum tar podczas indeksowania: " + tar_path);
            }
        }

        std::string tmp_path = index_path + ".tmp";
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            throw std::runtime_error("Nie można utworzyć pliku indeksu: " + tmp_path);
        }

        out.write(kIndexMagic, sizeof(kIndexMagic));
        uint64_t count = static_cast<uint64_t>(entries.size());
        out.write(reinterpret_cast<const char*>(&count), sizeof(count));

        for (const auto& e : entries) {
            out.write(reinterpret_cast<const char*>(&e.data_offset), sizeof(e.data_offset));
            out.write(reinterpret_cast<const char*>(&e.size), sizeof(e.size));
            out.write(reinterpret_cast<const char*>(&e.mtime), sizeof(e.mtime));
            uint32_t path_len = static_cast<uint32_t>(e.path.size());
            out.write(reinterpret_cast<const char*>(&path_len), sizeof(path_len));
            out.write(e.path.data(), static_cast<std::streamsize>(path_len));
        }

        if (!out) {
            std::error_code ec;
            fs::remove(tmp_path, ec);
            throw std::runtime_error("Błąd zapisu pliku indeksu: " + tmp_path);
        }
        out.close();

        std::error_code ec;
        fs::rename(tmp_path, index_path, ec);
        if (ec) {
            fs::remove(tmp_path, ec);
            throw std::runtime_error("Nie można zapisać indeksu docelowego: " + index_path);
        }

        return entries;
    }

    std::vector<TarIndexEntry> load_tar_index(const std::string& index_path) {
        std::ifstream in(index_path, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Nie można otworzyć pliku indeksu: " + index_path);
        }

        char magic[sizeof(kIndexMagic)];
        in.read(magic, sizeof(magic));
        if (in.gcount() != static_cast<std::streamsize>(sizeof(magic)) ||
            std::string(magic, sizeof(magic)) != std::string(kIndexMagic, sizeof(kIndexMagic))) {
            throw std::runtime_error("Niepoprawny lub przestarzały nagłówek pliku indeksu: " + index_path);
        }

        uint64_t count = 0;
        in.read(reinterpret_cast<char*>(&count), sizeof(count));
        if (!in) {
            throw std::runtime_error("Uszkodzony plik indeksu (brak liczby wpisów): " + index_path);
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
                throw std::runtime_error("Uszkodzony wpis w pliku indeksu: " + index_path);
            }
            e.path.resize(path_len);
            if (path_len > 0) {
                in.read(e.path.data(), static_cast<std::streamsize>(path_len));
                if (!in) {
                    throw std::runtime_error("Uszkodzona ścieżka w pliku indeksu: " + index_path);
                }
            }
            entries.push_back(std::move(e));
        }

        return entries;
    }

    void print_tar_index_human_readable(const std::vector<TarIndexEntry>& entries,
                                        std::ostream& os) {
        os << "Liczba wpisów: " << entries.size() << "\n";
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            os << "[" << i << "] "
               << "offset=" << e.data_offset << " B | "
               << "rozmiar=" << e.size << " B | "
               << "mtime=" << format_mtime_readable(e.mtime) << " (" << e.mtime << ") | "
               << "ścieżka=";
            os.write(e.path.data(), static_cast<std::streamsize>(e.path.size()));
            os << "\n";
        }
        if (!os) {
            throw std::runtime_error("Błąd zapisu zawartości indeksu na strumień wyjściowy.");
        }
    }

    const TarIndexEntry* find_tar_entry(const std::vector<TarIndexEntry>& entries,
                                        const std::string& requested_path) {
        for (const auto& e : entries) {
            if (e.path == requested_path) {
                return &e;
            }
        }

        std::string norm_req = strip_dot_slash(requested_path);
        for (const auto& e : entries) {
            if (strip_dot_slash(e.path) == norm_req) {
                return &e;
            }
        }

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
        std::ifstream in(tar_path, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Nie można otworzyć archiwum tar: " + tar_path);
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
                                         target.parent_path().string());
            }
        }

        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out) {
            throw std::runtime_error("Nie można utworzyć pliku wyjściowego: " + target.string());
        }

        extract_tar_entry_to_stream(tar_path, entry, out);
    }

} // namespace archivetools


