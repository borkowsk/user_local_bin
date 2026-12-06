/// @file
/// @brief Indeksowanie plików w katalogu z uwzględnieniem zawartości archiwów / Indexing files in a directory, including the contents of archives
/// @author GEMINI, under the supervision of W. T. Borkowski
/// @date 2026-12-06 (last modification)

#include "term_colors.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <iomanip>

namespace fs = std::filesystem;

//// Funkcja określająca typ pliku.
std::string get_file_type(const fs::path& filepath);

/// Funkcja parsująca wyjście z "unzip -l" i dopisująca wpisy do pliku TSV.
/// @return Zwraca liczbę przetworzonych plików.
int process_zip_archive(const fs::path& zip_path, const fs::path& base_dir, std::ofstream& out_tsv);

/// Funkcja parsująca wyjście z "unrar lt" i dopisująca wpisy do pliku TSV.
/// @return Zwraca liczbę przetworzonych plików.
int process_rar_archive(const fs::path& rar_path, const fs::path& base_dir, std::ofstream& out_tsv);

/// Funkcja parsująca wyjście z "tar -tvf" i dopisująca wpisy do pliku TSV (działa też dla tgz).
/// @return Zwraca liczbę przetworzonych plików.
int process_tar_archive(const fs::path& tar_path, const fs::path& base_dir, std::ofstream& out_tsv);

/// Funkcja parsująca wyjście z "7z l -slt" i dopisująca wpisy do pliku TSV.
/// @return Zwraca liczbę przetworzonych plików.
int process_7z_archive(const fs::path& archive_path, const fs::path& base_dir, std::ofstream& out_tsv);

/// Funkcja pomocnicza do konwersji czasu modyfikacji pliku na czytelny format ISO: "YYYY-MM-DD HH:MM:SS".
/// @return Zwraca sformatowany czas.
std::string format_time(const fs::file_time_type& ftime) {
    // C++17 wymaga konwersji system_clock na czas kalendarzowy
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now()
    );
    std::time_t cftime = std::chrono::system_clock::to_time_t(sctp);
    std::tm* gmt = std::localtime(&cftime);
    
    std::stringstream buffer;
    buffer << std::put_time(gmt, "%Y-%m-%d %H:%M:%S");
    return buffer.str();
}

/// Wyświetla informacje o użyciu programu.
void print_help(const char* prog_name) {
    std::cerr <<COLOR._1<<"Program do indeksowania zawartości katalogów wraz z archiwami pierwszego poziomu.\n";
    std::cerr <<"Użycie:\n\t"<<COLOR.NR<< prog_name << " <ścieżka do indeksowania> <plik wynikowy.tsv>"<<std::endl;
}

term_colors COLOR(true);

int main(int argc, char* argv[]) {
    if (argc < 3) {
        print_help(argv[0]);
        return 1;
    }

    fs::path target_dir = argv[1];
    fs::path output_tsv = argv[2];

    if (!fs::exists(target_dir) || !fs::is_directory(target_dir)) {
        std::cerr <<COLOR.NR<< "Błąd: Podana ścieżka nie istnieje lub nie jest katalogiem: "
                  <<COLOR._2<< target_dir << COLOR.NR <<std::endl;
        return 1;
    }

    std::ofstream out(output_tsv, std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        auto err = errno;
        std::cerr <<COLOR.ER<< "Błąd: Nie można utworzyć pliku wynikowego: '"
                  <<COLOR._2<< output_tsv <<COLOR.ER<<"' "
                  <<COLOR._1<<'['<<strerror(err)<<"]"
                  <<COLOR.NR<<std::endl;
        return 1;
    }

    // Nagłówek TSV
    out << "ROZMIAR\tDATA_MOD\tTYP\tŚCIEŻKA-WZGLĘDNA\n";

    std::cout << "Skanowanie katalogu: " << target_dir << " ...\n";
    std::uintmax_t file_count = 0;

    try {
        for (const auto& entry : fs::recursive_directory_iterator(target_dir, fs::directory_options::skip_permission_denied))
        {
            if (fs::is_regular_file(entry.status()))
            {
                try {
                    auto size = fs::file_size(entry);
                    auto fileTime = fs::last_write_time(entry);
                    std::string time_str = format_time(fileTime);
                    auto fileType = get_file_type(entry.path());

                    // Ścieżka względna względem skanowanego katalogu
                    fs::path rel_path = fs::relative(entry.path(), target_dir);

                    // Zapis w formacie TSV: Rozmiar \t Czas \t Typ (RAW) \t Ścieżka
                    out << size << "\t" << time_str << "\t" << fileType << "\t" << rel_path.generic_string() << "\n";
                    file_count++;

                    if(fileType == "ZIP!")
                    {
                        file_count+=process_zip_archive(entry.path(),target_dir,out);
                    }
                    else if(fileType == "RAR!")
                    {
                        file_count+=process_rar_archive(entry.path(),target_dir,out);
                    }
                    else if(fileType == "TAR!" || fileType == "TGZ!")
                    {
                        file_count+=process_tar_archive(entry.path(),target_dir,out);
                    }
                    else if(fileType == "7Z!")
                    {
                        file_count+=process_7z_archive(entry.path(),target_dir,out);
                    }

                    if (file_count % 1000 == 0)
                    {
                        std::cout << "\rPrzeskanowano plików: " << file_count << "... " << std::flush;
                    }
                } catch (const std::exception& e) {
                    // Ignorujemy pojedyncze pliki, do których brak dostępu (np. uprawnienia na starych płytach)
                    continue;
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr <<COLOR.NR<< "\nBłąd podczas iteracji: "
                  <<COLOR._1<<'['<< e.what() <<']'<< COLOR.NR <<std::endl;
    }

    out.close();
    std::cout << "\nZakończono pomyślnie! Łącznie zindeksowano plików: " << file_count << "\n";
    std::cout << "Wynik zapisano do: " << output_tsv << "\n";

    return 0;
}
