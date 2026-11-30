/// @file
/// @brief Tworzenie tabel z hashami i inną dodatkową informacją/Creating tables with hashes and other additional information
/// @author GEMINI, under the supervision of W. T. Borkowski

#include "hash_forge.hpp"
#include "term_colors.h"

#include <algorithm>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <filesystem>
#include <cstdio>
#include <array>

namespace fs = std::filesystem;

//bool verbose=true;

/// Deklaracja funkcji ekstrakcyjnej z archiwów.
fs::path prepare_file_for_hashing(const std::string& entry_path_str,
                                  const fs::path& base_dir,
                                  const fs::path& target_dir);



/// Wyświetla informacje o użyciu programu.
void print_help(const char* prog_name,const char* version=nullptr)
{
    if(version)
    {
        std::cout<<"Wersja:"<<version<<std::endl;
    }
    std::cout << "Użycie:\n\t" << prog_name
              << " <plik_indeksu.tsv> <tlsh|ssdeep|md5|sha256|file> <katalog_bazowy_archiwów>\n";
}

/**
 * @brief Próbuje otworzyć docelowy plik wyników haszowania; w razie błędu
 * wypisuje ostrzeżenie i otwiera plik o tej samej nazwie w katalogu /tmp.
 */
bool open_hash_output_with_fallback(const fs::path& preferred_path,
                                    std::ofstream& out,
                                    fs::path& actual_path) {
    errno = 0;
    out.open(preferred_path, std::ios::binary | std::ios::out | std::ios::trunc);
    if (out.is_open()) {
        actual_path = preferred_path;
        return true;
    }

    const int first_err = errno;
    const fs::path fallback_path = fs::path("/tmp") / preferred_path.filename();

    std::cerr <<COLOR.WR << "Ostrzeżenie: nie można otworzyć pliku wynikowego '"
              <<COLOR._2 << preferred_path.string()
              <<COLOR.WR << "' [" << std::strerror(first_err)
              << "]. Próbuję otworzyć w "
              <<COLOR._2 << "/tmp: '" << fallback_path.string()
              <<COLOR.NR << std::endl;

    errno = 0;
    out.open(fallback_path, std::ios::binary | std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        const int second_err = errno;
        std::cerr <<COLOR.ER << "Błąd: nie można otworzyć pliku wynikowego również w /tmp: '"
                  <<COLOR._2 << fallback_path.string()
                  <<COLOR.ER << "' [" << std::strerror(second_err)
                  <<COLOR.NR << std::endl;
        return false;
    }

    actual_path = fallback_path;
    std::cerr <<COLOR.WR << "Informacja: wyniki będą zapisywane do '"
              <<COLOR._2 << actual_path.string()
              <<COLOR.NR <<std::endl;
    return true;
}

term_colors COLOR{true}; ///< Klasa udostępniająca kolory, jeśli terminal to umożliwia.
unsigned TIME_LIMIT=60;
std::string IGNORED=" ARJ TAR RAR ZIP 7Z GZ TGZ "; ///< Typy, dla których nie robi się hashy (archiwa).

int main(int argc, char* argv[])
{
    std::cout<<COLOR._1<<"Program do tworzenia hashy dla listy plików w formacie tsv..."<<COLOR.NR<<std::endl<<std::flush;
    // Wymagamy teraz trzech argumentów (program + 3 parametry)
    if (argc < 4) {
        print_help(argv[0],__TIMESTAMP__);
        return 1;
    }

    fs::path index_tsv_path = argv[1];
    std::string hash_type = argv[2];
    fs::path base_dir = argv[3]; // Jawnie wskazany katalog bazowy skanowanych danych

    if (hash_type != "tlsh"
       && hash_type != "ssdeep"
       && hash_type != "sha256"
       && hash_type != "md5"
       && hash_type != "file" ) {
        std::cerr <<COLOR.ER<< "Błąd: Nieznany rodzaj skrótu. Wybierz 'tlsh','ssdeep','sha256','md5' lub 'file'."<<COLOR.NR<<std::endl;
        return 1;
    }

    // Walidacja dostępności zewnętrznego narzędzia CLI
    if (!is_tool_available((hash_type!="md5"?hash_type:hash_type+"sum"))) {
        std::cerr <<COLOR.ER<< "Błąd krytyczny: Narzędzie '" << hash_type << "' nie zostało znalezione w systemie (PATH)!\n";
        std::cerr <<COLOR.WR<< "Upewnij się, że jest zainstalowane i dostępne w zmiennych środowiskowych."<<COLOR.NR<<std::endl;
        return 1;
    }

    if (!fs::exists(index_tsv_path)) {
        std::cerr <<COLOR.ER<< "Błąd: Podany plik indeksu nie istnieje: " << index_tsv_path <<COLOR.NR<<std::endl;
        return 1;
    }

    if (!fs::exists(base_dir) || !fs::is_directory(base_dir)) {
        std::cerr <<COLOR.ER<< "Błąd: Podany katalog bazowy nie istnieje lub nie jest katalogiem: " << base_dir <<COLOR.NR<<std::endl;
        return 1;
    }

    // Tworzenie nazwy pliku wynikowego (np. "indeks.tsv" -na> "indeks.tlsh" / "indeks.ssdeep")
    // Plik wynikowy ląduje tam, gdzie plik indeksu (lub można to zmienić wg uznania)
    fs::path output_hash_path = index_tsv_path;
    output_hash_path.replace_extension("." + hash_type);

    std::ofstream out;
    fs::path actual_output_path;
    if (!open_hash_output_with_fallback(output_hash_path, out, actual_output_path)) {
        return 1; // lub rzucenie wyjątku / obsługa błędu zgodnie z resztą funkcji
    }

    // Generowanie unikalnej nazwy pliku błędów dla tej konkretnej instancji programu
    fs::path error_log_path = make_uniq_name("hashforge_err_","txt");

    // Katalog tymczasowy na wypakowywane pliki
    fs::path temp_dir = fs::temp_directory_path() / "hashed";
    //fs::path temp_dir = fs::current_path() / "tmp_hashed";
    fs::create_directories(temp_dir);

    std::ifstream in(index_tsv_path);
    std::string line;

    // Pomijamy nagłówek TSV
    std::getline(in, line);

    std::cout <<COLOR._1<< "Generowanie skrótów/opisów typu " << hash_type << " na podstawie: " << index_tsv_path <<COLOR.NR<<std::endl;
    std::cout <<COLOR._3<< "Katalog bazowy danych: "<<COLOR._2<< base_dir  <<COLOR.NR<<std::endl;
    std::uintmax_t processed_count = 0;

    unsigned file_count=0;
    while (std::getline(in, line)) {
        if (line.empty()) continue;

        std::stringstream ss(line);
        std::string size, date, type, path;

        // Poprawione wczytywanie rozdzielone tabulacją
        if (std::getline(ss, size, '\t') &&
            std::getline(ss, date, '\t') &&
            std::getline(ss, type, '\t') &&
            std::getline(ss, path, '\t')) {

            //POTWIERDZONE TYPY, ZWŁASZCZA ARCHIWÓW, MOGĄ MIEĆ NA KOŃCU '!'.
            if (!type.empty() && type.back() == '!')
            { type.pop_back(); }

            // NIE MA SENSU HASH-OWANIE ARCHIWÓW.
            if( !type.empty()
                &&  IGNORED.find(" "+type+" ") != std::string::npos
            )
            {
                std::cerr<<COLOR.WR<<"Ostrzeżenie: Pominięto plik " //"Warning: Skipped the file "
                         <<COLOR._1<<"'"<<COLOR._2<<path<<COLOR._1<<"'"
                         <<COLOR.WR<<" ze względu na typ " //" because of type "
                         <<COLOR._1<<"'"<<COLOR._3<<type<<COLOR._1<<"'"<<std::flush;
                std::cerr<<COLOR.NR<<std::endl;
                continue;
            }

            // Przygotowanie fizycznego pliku na dysku (wypakowanie / skopiowanie) z użyciem jawnego base_dir-rectory.
            fs::path physical_file = prepare_file_for_hashing(path, base_dir, temp_dir); //Jak coś nie wyszło to może też zwrócić pustą ścieżkę.
            //if(verbose) std::cout<<path<<" -> "<<physical_file<<std::endl;

            if (!physical_file.empty()
            && fs::exists(physical_file)
            && fs::file_size(physical_file) > 0
            )
            {
                std::string cmd;
                if (hash_type == "tlsh") {
                    cmd = "tlsh -f " + shell_quote(physical_file.string()) + " 2> " + shell_quote(error_log_path.string()) + " | sed 's/[[:space:]].*//'";
                } else if (hash_type == "ssdeep") {
                    cmd = "ssdeep -cbs " + shell_quote(physical_file.string()) + " 2> " + shell_quote(error_log_path.string()) + " | sed '1d'";
                } else if (hash_type == "file") {
                    cmd = "file " + shell_quote(physical_file.string()) + " 2> " + shell_quote(error_log_path.string());
                } else if (hash_type == "md5" || hash_type == "sha256") {
                    // standardowe narzędzia coreutils zwracają: <hash>  <nazwa_pliku>
                    // Używamy sed, aby odciąć wszystko od pierwszej spacji i zostawić sam hash.
                    cmd = hash_type + "sum " + shell_quote(physical_file.string()) + " 2> " + shell_quote(error_log_path.string()) + " | sed 's/[[:space:]].*//'";
                }

                errno=0;
                FILE* pipe = popen(cmd.c_str(), "r");
                if (errno==0 && pipe)
                {
                    std::array<char, 512> buffer{""};
                    std::string hash_output{};

                    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
                        hash_output += buffer.data();
                    }
                    pclose(pipe);

                    if (!hash_output.empty()) {
                        out <<'"'<< path << "\"," << hash_output;
                    }

                    when_pipe_errors_logged(error_log_path.string(),path,hash_type);
                }
                else
                {
                    std::cerr<<COLOR.WR<<"Błąd otwarcia potoku '"//"Error opening pipe '"
                             <<COLOR._2<<cmd<<COLOR.WR<<"'"<<COLOR.NR<<std::endl;
                    perror("popen");
                }
            }

            file_count++;

            if (file_count<100 || file_count % 10 == 0)
            {
                std::cout <<COLOR.NR<< "\rOpracowano plików: "<<COLOR._1<< file_count <<COLOR.NR<<"...  "<< std::flush;
            }

            std::error_code ec;
            fs::remove(physical_file, ec);
            if(ec)
            {
                std::cerr<<COLOR.ER<<"Usuwanie pliku zwróciło kod błędu '"//"file remove return error code '"
                         <<COLOR._2<<ec<<COLOR.ER<<"' "<<COLOR.NR<<std::endl;
            }
            processed_count++;
        }
    }

    out.close();

    // Sprzątanie pliku błędów danej instancji
    std::error_code ec;
    fs::remove(error_log_path, ec);

    //fs::remove_all(temp_dir, ec); //To może popsuć działanie innej kopii programu!!!
    //if(ec) std::cout<<"fs::remove return error code '"<<ec<<"'"<<std::endl;

    std::cout <<COLOR._1<< "\nZakończono! Przetworzono wpisów: " <<COLOR._2<< processed_count <<COLOR.NR<< "\n";
    std::cout <<COLOR._1<< "Wynik zapisano do: " <<COLOR._2<< output_hash_path <<COLOR.NR<<std::endl;

    return 0;
}
