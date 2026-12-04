/**
 * @file from_tar.hpp
 * @brief Indeksowanie offsetów bajtowych archiwów TAR oraz szybki odczyt plików przez seek.
 * Created by borkowsk on 28.11.26.
 * @authors GEMINI AI and W. Borkowski
 * @date 2026-12-04 (last modifications)
 */

#pragma once

#include "from_tar_index.hpp"

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace archivetools {

/**
 * @brief Pojedynczy wpis w indeksie archiwum TAR.
 */
    struct TarIndexEntry {
        /** @brief Surowa ścieżka pliku wewnątrz archiwum TAR (zapisana bajt w bajt). */
        std::string path;
        /** @brief Offset bajtowy początku danych pliku w pliku TAR. */
        uint64_t data_offset = 0;
        /** @brief Rozmiar danych pliku w bajtach. */
        uint64_t size = 0;
        /** @brief Czas modyfikacji pliku (znacznik czasu Unix / mtime z nagłówka TAR). */
        int64_t mtime = 0;
    };

/**
 * @brief Przygotowuje ścieżkę pliku .tar do pracy:
 * - dla zwykłego .tar zwraca `archive_path`,
 * - dla .tar.gz / .tgz rozpakowuje do .tar obok archiwum (jeśli są prawa zapisu i >= 100 MB wolnego miejsca)
 *   albo do katalogu awaryjnego (z haszem ścieżki), jeśli włączono tryb awaryjny.
 * @param archive_path Ścieżka do pliku .tar, .tar.gz lub .tgz.
 * @param alt_cfg Konfiguracja katalogu awaryjnego.
 * @return Ścieżka do gotowego pliku .tar.
 * @throws std::runtime_error W razie błędu dekompresji lub braku możliwości zapisu.
 */
    std::string prepare_tar_archive(const std::string& archive_path,
                                    const from_tar_index::AltIndexConfig& alt_cfg = {});

/**
 * @brief Zwraca domyślną ścieżkę pliku indeksu powiązanego z archiwum TAR.
 * @param tar_path Ścieżka do pliku archiwum TAR.
 * @return Ścieżka do pliku indeksu (np. `<tar_path>.fidx`).
 */
    std::string default_tar_index_path(const std::string& tar_path);

/**
 * @brief Ustala ścieżkę istniejącego indeksu do odczytu (lokalnego lub z katalogu awaryjnego).
 */
    bool locate_tar_index(const std::string& index_path,
                          const from_tar_index::AltIndexConfig& alt_cfg,
                          std::string& out_path);

/**
 * @brief Skanuje całe archiwum TAR, buduje indeks z offsetami i zapisuje go na dysk.
 */
    std::vector<TarIndexEntry> build_and_save_tar_index(
            const std::string& tar_path,
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg = {},
            std::string* saved_index_path = nullptr);

/**
 * @brief Wczytuje zapisany wcześniej indeks binarny z dysku.
 */
    std::vector<TarIndexEntry> load_tar_index(
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg = {});

/**
 * @brief Wypisuje zawartość indeksu w czytelnej dla człowieka postaci tekstowej.
 */
    void print_tar_index_human_readable(const std::vector<TarIndexEntry>& entries,
                                        std::ostream& os);

/**
 * @brief Wyszukuje wpis odpowiadający wskazanej ścieżce lub nazwie pliku.
 */
    const TarIndexEntry* find_tar_entry(const std::vector<TarIndexEntry>& entries,
                                        const std::string& requested_path);

/**
 * @brief Wydobywa wpis z archiwum TAR bezpośrednio do pliku na dysku z użyciem seek.
 */
    void extract_tar_entry_to_file(const std::string& tar_path,
                                   const TarIndexEntry& entry,
                                   const std::string& out_dir);

/**
 * @brief Wydobywa wpis z archiwum TAR na wskazany strumień wyjściowy z użyciem seek.
 */
    void extract_tar_entry_to_stream(const std::string& tar_path,
                                     const TarIndexEntry& entry,
                                     std::ostream& os);

} // namespace archivetools

