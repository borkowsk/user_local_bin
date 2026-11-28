/**
 * @file from_tar.hpp
 * @brief Indeksowanie offsetów bajtowych archiwów TAR oraz szybki odczyt plików przez seek.
 * Created by borkowsk on 28.11.26.
 */

#pragma once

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
 * @brief Zwraca domyślną ścieżkę pliku indeksu powiązanego z archiwum TAR.
 * @param tar_path Ścieżka do pliku archiwum TAR.
 * @return Ścieżka do pliku indeksu (np. `<tar_path>.fidx`).
 */
    std::string default_tar_index_path(const std::string& tar_path);

/**
 * @brief Skanuje całe archiwum TAR, buduje indeks z offsetami i zapisuje go na dysk.
 * @param tar_path Ścieżka do wejściowego archiwum TAR.
 * @param index_path Ścieżka docelowego pliku indeksu.
 * @return Wektor wyodrębnionych wpisów indeksowych.
 * @throws std::runtime_error W razie błędu odczytu archiwum lub zapisu indeksu.
 */
    std::vector<TarIndexEntry> build_and_save_tar_index(const std::string& tar_path,
                                                        const std::string& index_path);

/**
 * @brief Wczytuje zapisany wcześniej indeks binarny z dysku.
 * @param index_path Ścieżka do pliku indeksu.
 * @return Wektor wczytanych wpisów indeksowych.
 * @throws std::runtime_error Gdy plik nie istnieje, ma zły nagłówek lub jest uszkodzony.
 */
    std::vector<TarIndexEntry> load_tar_index(const std::string& index_path);

/**
 * @brief Wypisuje zawartość indeksu w czytelnej dla człowieka postaci tekstowej.
 * @param entries Kolekcja wpisów z indeksu TAR.
 * @param os Strumień wyjściowy (np. @c std::cout).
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
 * @param os Strumień docelowy (np. @c std::cout lub strumień pliku).
 * @throws std::runtime_error Rzuca wyjątek w razie błędu wykonania funkcji `seek` albo błędu odczytu TAR albo błędu zapisu do strumienia.
 */
    void extract_tar_entry_to_stream(const std::string& tar_path,
                                     const TarIndexEntry& entry,
                                     std::ostream& os);

} // namespace archivetools
