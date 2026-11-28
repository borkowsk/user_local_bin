/**
 * @file from_tar_main.cpp
 * @brief Program CLI budujący indeks TAR, wypisujący go tekstowo lub wydobywający plik przez seek.
 * Created by borkowsk on 28.11.26.
 */

#include "from_tar.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

/**
 * @brief Wyświetla informację o sposobie wywołania programu na standardowe wyjście błędów.
 * @param prog_name Nazwa programu (@c argv[0]).
 */
    void print_usage(const char* prog_name) {
        std::cerr << "Użycie:\n"
                  << "  " << prog_name << " <archiwum.tar>                      "
                  << "(buduje lub przebudowuje indeks)\n"
                  << "  " << prog_name << " <archiwum.tar> --list|-l            "
                  << "(wypisuje zawartość indeksu w postaci tekstowej)\n"
                  << "  " << prog_name << " <archiwum.tar> <plik> [katalog|--stdout] "
                  << "(wydobywa plik z użyciem indeksu)\n";
    }

} // namespace

/**
 * @brief Punkt wejścia programu @c fromtar.
 * @param argc Liczba argumentów wiersza poleceń.
 * @param argv Tablica argumentów wiersza poleceń.
 * @return Kod wyjścia: @c 0 sukces, @c 1 błąd, @c 2 nie znaleziono pliku w archiwum.
 */
int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    std::string tar_path = argv[1];
    std::string second_arg = (argc >= 3) ? argv[2] : "";
    std::string third_arg = (argc >= 4) ? argv[3] : "";

    std::string index_path = archivetools::default_tar_index_path(tar_path);
    bool list_index = (argc >= 3 && (second_arg == "--list" || second_arg == "-l"));

    try {
        std::vector<archivetools::TarIndexEntry> entries;

        // Wywołanie z jednym parametrem zawsze przebudowuje indeks od nowa;
        // w pozostałych przypadkach indeks tworzony jest tylko wtedy, gdy jeszcze nie istnieje.
        if (argc == 2 || !fs::exists(index_path)) {
            std::cerr << "Buduję indeks dla: " << tar_path << "\n";
            entries = archivetools::build_and_save_tar_index(tar_path, index_path);
        } else {
            entries = archivetools::load_tar_index(index_path);
        }

        if (argc == 2) {
            std::cerr << "Zindeksowano wpisów: " << entries.size()
                      << " -> " << index_path << "\n";
            return 0;
        }

        if (list_index) {
            archivetools::print_tar_index_human_readable(entries, std::cout);
            std::cout.flush();
            return 0;
        }

        const archivetools::TarIndexEntry* found =
                archivetools::find_tar_entry(entries, second_arg);
        if (!found) {
            std::cerr << "Błąd: Nie znaleziono pliku '" << second_arg
                      << "' w archiwum '" << tar_path << "'.\n";
            return 2;
        }

        if (third_arg == "--stdout") {
            archivetools::extract_tar_entry_to_stream(tar_path, *found, std::cout);
            std::cout.flush();
        } else {
            archivetools::extract_tar_entry_to_file(tar_path, *found, third_arg);
        }

        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Błąd: " << ex.what() << "\n";
        return 1;
    }
}

