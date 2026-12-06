/**
 * @file from_tar.hpp
 * @brief Indeksowanie offsetów bajtowych archiwów TAR oraz szybki odczyt plików przez seek.
 * Created by borkowsk on 28.11.26.
 * @authors GEMINI AI and W. Borkowski
 * @date 2026-12-06 (last modification)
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
 * @param index_path Domyślna ścieżka pliku indeksu obok archiwum TAR.
 * @param alt_cfg Konfiguracja katalogu awaryjnego.
 * @param out_path Wykryta ścieżka pliku indeksu, jeśli istnieje.
 * @return @c true, jeśli znaleziono plik indeksu.
 */
    bool locate_tar_index(const std::string& index_path,
                          const from_tar_index::AltIndexConfig& alt_cfg,
                          std::string& out_path);

/**
 * @brief Skanuje całe archiwum TAR, buduje indeks z offsetami i zapisuje go na dysk.
 * (w razie braku praw zapisu i włączenia opcji awaryjnej — w katalogu alternatywnym).
 * @param tar_path Ścieżka do wejściowego archiwum TAR.
 * @param index_path Ścieżka docelowego pliku indeksu.
 * @param alt_cfg Konfiguracja katalogu awaryjnego.
 * @param saved_index_path Opcjonalny wskaźnik na string, do którego trafi faktyczna ścieżka zapisanego indeksu.
 * @return Wektor wyodrębnionych wpisów indeksowych.
 * @throws std::runtime_error W razie błędu odczytu archiwum lub zapisu indeksu.
 */
    std::vector<TarIndexEntry> build_and_save_tar_index(
            const std::string& tar_path,
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg = {},
            std::string* saved_index_path = nullptr);

/**
 * @brief Wczytuje zapisany wcześniej indeks binarny z dysku.
 * @param index_path Ścieżka do pliku indeksu.
 * @param alt_cfg Konfiguracja katalogu awaryjnego.
 * @return Wektor wczytanych wpisów indeksowych.
 * @throws std::runtime_error Gdy plik nie istnieje, ma zły nagłówek lub jest uszkodzony.
 */
    std::vector<TarIndexEntry> load_tar_index(
            const std::string& index_path,
            const from_tar_index::AltIndexConfig& alt_cfg = {});

/**
 * @brief Wypisuje zawartość indeksu w czytelnej dla człowieka postaci tekstowej.
 * @param entries Kolekcja wpisów z indeksu TAR.
 * @param os Strumień wyjściowy (np. std::cout).
 * @throws std::runtime_error W razie błędu zapisu do strumienia wyjściowego.
 */
    void print_tar_index_human_readable(const std::vector<TarIndexEntry>& entries,
                                        std::ostream& os);

/**
 * @brief Wyszukuje wpis odpowiadający wskazanej ścieżce lub nazwie pliku.
 * @param entries Kolekcja wpisów z indeksu TAR.
 * @param requested_path Ścieżka lub nazwa poszukiwanego pliku.
 * @return Wskaźnik do znalezionego wpisu albo @c nullptr, gdy brak dopasowania.
 */
    const TarIndexEntry* find_tar_entry(const std::vector<TarIndexEntry>& entries,
                                        const std::string& requested_path);

/**
 * @brief Wydobywa wpis z archiwum TAR bezpośrednio do pliku na dysku z użyciem seek.
 * @param tar_path Ścieżka do archiwum TAR.
 * @param entry Wpis indeksowy określający offset i rozmiar danych.
 * @param out_dir Katalog docelowy (puste oznacza bieżący katalog roboczy).
 * @throws std::runtime_error W razie błędu tworzenia katalogów, plików lub odczytu TAR.
 */
    void extract_tar_entry_to_file(const std::string& tar_path,
                                   const TarIndexEntry& entry,
                                   const std::string& out_dir);

/**
 * @brief Wydobywa wpis z archiwum TAR na wskazany strumień wyjściowy z użyciem seek.
 * @param tar_path Ścieżka do archiwum TAR.
 * @param entry Wpis indeksowy określający offset i rozmiar danych.
 * @param os Strumień docelowy (np. std::cout lub strumień pliku).
 * @throws std::runtime_error Rzuca wyjątek w razie błędu wykonania funkcji `seek` albo błędu odczytu TAR
 *                          , albo błędu zapisu do strumienia.
 */
    void extract_tar_entry_to_stream(const std::string& tar_path,
                                     const TarIndexEntry& entry,
                                     std::ostream& os);

} // namespace archivetools

