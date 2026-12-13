/// @file
/// @brief Tworzenie tabel z hashami i inną dodatkową informacją/Creating tables with hashes and other additional information
/// @author GEMINI, under the supervision of W. T. Borkowski
/// @date 2026-12-11 (last modification)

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
                                  const fs::path& target_dir,
                                  long& elapsed_time,
                                  bool& do_not_del_returned
    );

/// Wyświetla informacje o użyciu programu.
void print_help(const char* prog_name,const char* version=nullptr)
{
    if(version)
    {
        std::cout<<"Wersja:"<<version<<std::endl;
    }
    std::cout << "Użycie:\n\t" << prog_name
              << " <plik_indeksu.tsv> <tlsh|ssdeep|md5|sha256|file> <katalog_bazowy_archiwów> [LIMIT CZASU] [SKIP]\nGdzie\n";
    std::cout << "LIMIT CZASU  —  maksymalny czas w sekundach na rozpakowanie 100MB\n";
    std::cout << "SKIP — numer wiersza lub ścieżka w pliku indeksu, od którego należy podjąć przerwaną pracę."<<std::endl;
}

namespace {

    bool is_non_negative_integer(const std::string& s) {
        if (s.empty()) {
            return false;
        }
        for (unsigned char c : s) {
            if (!std::isdigit(c)) {
                return false;
            }
        }
        return true;
    }

    bool extract_tsv_path(const std::string& line, std::string& out_path) {
        std::istringstream ss(line);
        std::string size, date, type;
        return std::getline(ss, size, '\t') &&
               std::getline(ss, date, '\t') &&
               std::getline(ss, type, '\t') &&
               std::getline(ss, out_path, '\t');
    }

} // namespace

/**
 * @brief Przesuwa strumień wejściowy `in` (listę wejściową TSV) do wskazanej pozycji
 *        (numeru rekordu po nagłówku) lub do wiersza o wskazanej ścieżce (4. kolumna).
 *
 * Strumień `in` służy wyłącznie do odczytu.
 *
 * @param in Strumień wejściowy TSV (po odczytaniu linii nagłówka).
 * @param skip_target Numer pozycji (0-based) lub dokładna ścieżka z 4. kolumny.
 * @return Liczba pominiętych wierszy danych (0, jeśli nic nie pominięto lub nie znaleziono).
 */
std::size_t skip_input(std::istream& in, const std::string& skip_target) {
    if (skip_target.empty() || !in) {
        return 0;
    }

    const bool numeric_mode = is_non_negative_integer(skip_target);
    std::size_t target_index = 0;

    if (numeric_mode) {
        char* end_ptr = nullptr;
        unsigned long long parsed = std::strtoull(skip_target.c_str(), &end_ptr, 10);
        if (end_ptr == skip_target.c_str() || *end_ptr != '\0') {
            return 0;
        }
        target_index = static_cast<std::size_t>(parsed);
    }

    std::size_t skipped = 0;
    while (true) {
        std::streampos line_pos = in.tellg();
        if (line_pos < 0) {
            return 0;
        }

        std::string line;
        if (!std::getline(in, line)) {
            break;
        }

        if (line.empty()) {
            continue;
        }

        bool matched = false;
        if (numeric_mode) {
            matched = (skipped == target_index);
        } else {
            std::string path;
            matched = (extract_tsv_path(line, path) && path == skip_target);
        }

        if (matched) {
            in.clear();
            //if (!in.seekg(line_pos)) { return 0; } //??? To przywraca ścieżkę, która już była obrobiona.
            return skipped;
        }

        ++skipped;
    }

    std::cerr <<COLOR.WR<< "Ostrzeżenie: nie znaleziono '" << skip_target
              << "' na wejściu TSV."<<COLOR.NR<<std::endl;
    return 0;
}

//std::cerr <<COLOR.WR<< "Ostrzeżenie: nie znaleziono '" << skip_target<< "' na wejściu TSV."<<COLOR.NR<<std::endl;

/**
 * @brief Próbuje otworzyć docelowy plik wyników haszowania; w razie błędu
 * wypisuje ostrzeżenie i otwiera plik o tej samej nazwie w katalogu /tmp.
 */
bool open_hash_output_with_fallback(const fs::path& preferred_path,
                                    bool append,
                                    std::ofstream& out,
                                    fs::path& actual_path)
{
    errno = 0;
    if(!append)
        out.open(preferred_path, std::ios::binary | std::ios::out | std::ios::trunc);
    else
        out.open(preferred_path, std::ios::binary | std::ios::out | std::ios::app);

    if (out.is_open()) {
        actual_path = preferred_path;
        return true;
    }

    const int first_err = errno;
    const fs::path fallback_path = fs::path("/tmp") / preferred_path.filename();

    std::cerr <<COLOR.WR << "Ostrzeżenie: nie można otworzyć pliku wynikowego '"
              <<COLOR._2 << preferred_path.string()
              <<COLOR.WR << "' [" <<COLOR._1<< std::strerror(first_err)
              <<COLOR.WR << "]. Próbuję otworzyć w katalogu awaryjnym: '"
              <<COLOR._2 << fallback_path.string() <<COLOR.WR<<"' "
              <<COLOR.NR << std::endl;

    errno = 0;
    if(!append)
        out.open(fallback_path, std::ios::binary | std::ios::out | std::ios::trunc);
    else
        out.open(fallback_path, std::ios::binary | std::ios::out | std::ios::app);

    if (!out.is_open()) {
        const int second_err = errno;
        std::cerr <<COLOR.ER << "Błąd: nie można otworzyć pliku wynikowego również w katalogu tymczasowym: '"
                  <<COLOR._2 << fallback_path.string()
                  <<COLOR.ER << "' [" <<COLOR._1<< std::strerror(second_err)<<COLOR.ER<<"] "
                  <<COLOR.NR << std::endl;
        return false;
    }

    actual_path = fallback_path;
    std::cerr <<COLOR.WR << "Informacja: wyniki będą zapisywane do '"
              <<COLOR._2 << actual_path.string() <<COLOR.WR<< "' "
              <<COLOR.NR <<std::endl;
    return true;
}


term_colors COLOR{true}; ///< Klasa udostępniająca kolory, jeśli terminal to umożliwia.
unsigned TIME_LIMIT=20; ///< Podstawowy limit czasu wykonania pojedynczej ekstrakcji z pliku archiwum.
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
    TIME_LIMIT=(argc>4?atol(argv[4]):4); //Domyślny czas to 4s na wypakowanie 100MB - raczej spory.
    std::string SKIP=(argc>5?argv[5]:"");

    if (hash_type != "tlsh"
       && hash_type != "ssdeep"
       && hash_type != "sha256"
       && hash_type != "md5"
       && hash_type != "file" ) {
        std::cerr <<COLOR.ER<< "\nBłąd: Nieznany rodzaj skrótu. Wybierz 'tlsh','ssdeep','sha256','md5' lub 'file'."<<COLOR.NR<<std::endl;
        return 2;
    }

    // Walidacja dostępności zewnętrznego narzędzia CLI
    if (!is_tool_available((hash_type!="md5"?hash_type:hash_type+"sum"))) {
        std::cerr <<COLOR.ER<< "\nBłąd krytyczny: Narzędzie '" << hash_type
                  <<"' nie zostało znalezione w systemie (PATH)!\n";
        std::cerr <<COLOR.WR<< "Upewnij się, że jest zainstalowane i dostępne w zmiennych środowiskowych."<<COLOR.NR<<std::endl;
        return 2;
    }

    if( TIME_LIMIT==0 ) {
        std::cerr <<COLOR.ER<< "\nBłąd krytyczny: TIME LIMIT musi być większy od zera!"<<COLOR.NR<<std::endl;
        return 4;
    }

    if (!fs::exists(index_tsv_path)) {
        std::cerr <<COLOR.ER<< "\nBłąd: Podany plik indeksu nie istnieje: '" << index_tsv_path
                  <<COLOR.ER<<"' "<<COLOR.NR<<std::endl;
        return 1;
    }

    if (!fs::exists(base_dir) || !fs::is_directory(base_dir)) {
        std::cerr <<COLOR.ER<< "\nBłąd: Podany katalog bazowy nie istnieje lub nie jest katalogiem: '" << base_dir
                  <<COLOR.ER<<"' "<<COLOR.NR<<std::endl;
        return 3;
    }

    // Otwarcie pliku wejściowego
    std::ifstream in(index_tsv_path);
    std::string line;

    // Pomijamy nagłówek TSV
    std::getline(in, line);

    // Ewentualnie pomijamy część pozycji indeksu, jako już wcześniej zrobione.
    bool out_append=false;  // Jeśli pomijamy, to otwieramy plik OUT w trybie APPEND!
    size_t skipped_lines=0; // Ile linii wejścia zostało pominiętych.
    if(!SKIP.empty()) //Czy w string-u SKIP jest informacja, od jakiej ścieżki, lub jakiej pozycji należy podjąć pracę?
    {
        skipped_lines=skip_input(in, SKIP);
        if(skipped_lines==0){
            std::cerr<<COLOR.ER<<"\nNie udało się przesunąć wejścia. Przerywam!"
                     <<COLOR.NR<<std::endl;
            return -5;
        }
        out_append=true;
    }

    // Tworzenie nazwy pliku wynikowego (np. "indeks.tsv" -na> "indeks.tlsh" / "indeks.ssdeep")
    // Plik wynikowy ląduje tam, gdzie plik indeksu (lub można to zmienić wg uznania)
    fs::path output_hash_path = index_tsv_path;
    output_hash_path.replace_extension("." + hash_type);

    // Otwieranie pliku wynikowego z opcją awaryjną, gdy nie można pisać w normalnym katalogu.
    std::ofstream out;
    fs::path actual_output_path;
    if (!open_hash_output_with_fallback(output_hash_path,out_append,out, actual_output_path)) {
        std::cerr <<COLOR.ER<< "\nBłąd krytyczny: Nie można otworzyć pliku wyjściowego!"
                  <<COLOR.NR<<std::endl;
        return -1; // lub rzucenie wyjątku / obsługa błędu zgodnie z resztą funkcji
    }

    // Generowanie unikalnej nazwy pliku błędów dla tej konkretnej instancji programu
    fs::path error_log_path = make_uniq_name("hashforge_err_","txt");

    // Katalog tymczasowy na wypakowywane pliki
    fs::path temp_dir = fs::temp_directory_path() / "hashed";
    //fs::path temp_dir = fs::current_path() / "tmp_hashed";
    fs::create_directories(temp_dir);

    std::cout <<COLOR._1<< "Generowanie skrótów/opisów typu "<<COLOR._3<< hash_type <<COLOR._1<< " na podstawie: " << index_tsv_path <<COLOR.NR<<std::endl;
    std::cout <<COLOR._3<< "Katalog bazowy danych: "<<COLOR._2<< base_dir  <<COLOR.NR<<std::endl;
    std::uintmax_t line_count = 0;

    long     last_extraction_time=0; //Czas ostatniej ekstrakcji pliku z archiwum w sekundach. Zero, jeśli krócej.
    unsigned file_count=skipped_lines; //Jeśli nic nie "skip-neliśmy" to `skipped_lines == 0`.

    while (std::getline(in, line)) // Wczytanie kolejnej linii pliku tsv.
    {
        line_count++; //Zaliczone...

        std::string size, date, type, path; //Musi być poza try{} bo jest używane w catch(){}
        try
        {
            if(line.empty()) continue; // Ta linia jest pusta!

            std::stringstream ss(line); //Ułatwiamy sobie czytanie składowych linii.

            // Poprawione wczytywanie rozdzielone tabulacją
            if(std::getline(ss, size, '\t') &&
               std::getline(ss, date, '\t') &&
               std::getline(ss, type, '\t') &&
               std::getline(ss, path, '\t'))
            {

                //POTWIERDZONE TYPY, ZWŁASZCZA ARCHIWÓW, MOGĄ MIEĆ NA KOŃCU '!'.
                if(!type.empty() && type.back() == '!')
                { type.pop_back(); }

                // NIE MA SENSU HASH-OWANIE ARCHIWÓW.
                if(!type.empty()
                   && IGNORED.find(" " + type + " ") != std::string::npos
                        )
                {
                    std::cerr << COLOR.WR << "\nOstrzeżenie: Pominięto plik " //"Warning: Skipped the file" << " "
                              << COLOR._1 << "'" << COLOR._2 << path << COLOR._1 << "'"
                              << COLOR.WR << " ze względu na typ " //-> " "<<"because of type"<<" "
                              << COLOR._1 << "'" << COLOR._3 << type << COLOR._1 << "'" << std::flush;
                    std::cerr << COLOR.NR << std::endl;
                    file_count++; //Pominięty to też "procesowany"!
                    continue;
                }

                try
                {
                    if(std::stoull(size) == 0)
                    {
                        std::cerr << COLOR.WR << "\nOstrzeżenie: Pominięto plik " //"Warning: Skipped the file"<<" "
                                  << COLOR._1 << "'" << COLOR._2 << path << COLOR._1 << "'"
                                  << COLOR.WR << " ze względu zerowy rozmiar. " //-> " "<<"because of size"<<" "
                                  << std::flush;
                        std::cerr << COLOR.NR << std::endl;
                        file_count++; //Pominięty to też "procesowany"!
                        continue;
                    }
                } catch(std::runtime_error err)
                {
                    std::cerr << COLOR.ER << "\nBłąd konwersji rozmiaru pliku '" << size << "' na liczbę ["
                              << COLOR._1 << err.what() << COLOR.ER << ']'
                              << COLOR.NR << std::endl;
                }

                // Przygotowanie fizycznego pliku na dysku (wypakowanie / skopiowanie) z użyciem jawnego base_dir-rectory.
                bool do_not_del_returned = true;
                fs::path physical_file = prepare_file_for_hashing(path, base_dir, temp_dir, last_extraction_time,
                                                                  do_not_del_returned); //Jak coś nie wyszło to może też zwrócić pustą ścieżkę.
                //if(verbose) std::cout<<path<<" -> "<<physical_file<<std::endl;

                if(!physical_file.empty()
                   && fs::exists(physical_file)
                   && fs::file_size(physical_file) > 0
                        )
                {
                    // PRZYGOTOWANIE KOMENDY DLA popen
                    std::string cmd;
                    if(hash_type == "tlsh")
                    {
                        cmd = "tlsh -f " + shell_quote(physical_file.string()) + " 2> " +
                              shell_quote(error_log_path.string()) + " | sed 's/[[:space:]].*//'";
                    } else if(hash_type == "ssdeep")
                    {
                        cmd = "ssdeep -cbs " + shell_quote(physical_file.string()) + " 2> " +
                              shell_quote(error_log_path.string()) + " | sed '1d'";
                    } else if(hash_type == "file")
                    {
                        cmd = "file " + shell_quote(physical_file.string()) + " 2> " + shell_quote(error_log_path.string());
                    } else if(hash_type == "md5" || hash_type == "sha256")
                    {
                        // standardowe narzędzia coreutils zwracają: <hash>  <nazwa_pliku>
                        // Używamy sed, aby odciąć wszystko od pierwszej spacji i zostawić sam hash.
                        cmd = hash_type + "sum " + shell_quote(physical_file.string()) + " 2> " +
                              shell_quote(error_log_path.string()) + " | sed 's/[[:space:]].*//'";
                    }

                    /// WŁAŚCIWE WYKONANIE popen I ZAPIS DO PLIKU WYJŚCIOWEGO
                    errno = 0;
                    FILE *pipe = popen(cmd.c_str(), "r");
                    if(errno == 0 && pipe)
                    {
                        std::array<char, 512> buffer{""};
                        std::string hash_output{};

                        while(fgets(buffer.data(), buffer.size(), pipe) != nullptr)
                        {
                            hash_output += buffer.data();
                        }
                        pclose(pipe);

                        // ZAPIS TEGO CO WYPRODUKOWAŁO popen
                        if(!hash_output.empty())
                        {
                            bool properly_ends = hash_output.back() == '\n';
                            out << '"' << path << "\"," << hash_output << (properly_ends?"":"\n");
                            out.flush();
                        }

                        when_pipe_errors_logged(error_log_path.string(), path, hash_type);
                    } else
                    {
                        auto err = errno;
                        std::cerr << COLOR.WR << "\nBłąd otwarcia potoku '"//"Error opening pipe '"
                                  << COLOR._2 << cmd << COLOR.WR << "' "
                                  << COLOR._1 << '[' << strerror(err) << ']'
                                  << COLOR.NR << std::endl;
                    }
                } else
                {
                    std::cerr << COLOR.ER << "\nPlik " << COLOR._2 << path
                              << COLOR.ER << " niespodziewanie jest zerowy. Chyba nie udało się go wypakować."
                              << COLOR.NR << std::endl;
                }

                // Kasuje tylko, gdy to jest konieczne, bo był tymczasowy.
                if(!do_not_del_returned)
                {
                    std::error_code ec;
                    fs::remove(physical_file, ec);
                    if(ec)
                    {
                        std::cerr << COLOR.ER << "\nUsuwanie pliku zwróciło błąd "//"file remove return error code '"
                                  << COLOR._2 << '[' << ec.message() << ']' << COLOR.NR << std::endl;
                    }
                }

            }

        } catch(const std::runtime_error& err){
                std::cerr<<COLOR.ER<<"\nRun-time exception ["
                         <<COLOR._1<<err.what()
                         <<COLOR.ER<<"] for the file '"
                         <<COLOR._2<<path<<COLOR.ER<<"', which is therefore skipped. "
                         <<COLOR.NR<<std::endl;
        } catch(...) {
                std::cerr<<COLOR.ER<<"\nUnexpected exception for the file '"
                         <<COLOR._2<<path<<COLOR.ER<<"', which is therefore skipped. "
                         <<COLOR.NR<<std::endl;
        }

        file_count++; //Kolejny plik obrobiony albo pominięty.

        if (file_count<100 || last_extraction_time>0 || file_count % 10 == 0)
        {
            std::cout <<COLOR.NR<< "\rOpracowano plików: "<<COLOR._1<< file_count <<COLOR.NR<<"...  "<< std::flush;
        }

    }

    out.close();

    // Sprzątanie pliku błędów danej instancji
    std::error_code ec;
    fs::remove(error_log_path, ec);

    std::cout << COLOR._1 << "\nZakończono! Przetworzono wpisów: " << COLOR._2 << line_count;
    std::cout << COLOR._1 << "\nWynik zapisano do: " <<COLOR._2<< output_hash_path <<COLOR.NR<<std::endl;

    return 0;
}
