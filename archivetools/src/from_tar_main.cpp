/**
 * @file from_tar_main.cpp
 * @brief Program CLI budujący indeks TAR i TAR.GZ, wypisujący go tekstowo lub wydobywający plik przez seek.
 * @details Dla plików gzipowanych najpierw wydobywany jest tar. Przy braku miejsca lub praw zapisu do katalogu tymczasowego.
 * Created by borkowsk on 28.11.26.
 * @authors GEMINI AI and W. Borkowski
 * @date 2026-12-06 (last modification)
 */

#include "from_tar.hpp"
#include "term_colors.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

/**
 * @brief Wyświetla informację o sposobie wywołania programu na standardowe wyjście błędów.
 * @param prog_name Nazwa programu (@c argv[0]).
 */
    void print_usage(const char* prog_name) {
        std::cerr <<COLOR._1<< "Użycie:\n"<<COLOR.NR
                  << "  " << prog_name << " [--altd|--altd=<katalog>] <archiwum.tar|.tar.gz|.tgz>                      "
                  << "(buduje lub przebudowuje indeks)\n"
                  << "  " << prog_name << " [--altd|--altd=<katalog>] <archiwum.tar|.tar.gz|.tgz> --list|-l            "
                  << "(wypisuje zawartość indeksu w postaci tekstowej)\n"
                  << "  " << prog_name << " [--altd|--altd=<katalog>] <archiwum.tar|.tar.gz|.tgz> <plik> [katalog|--stdout] "
                  << "(wydobywa plik z użyciem indeksu)\n";
    }

} // namespace

term_colors COLOR{true};

/**
 * @brief Punkt wejścia programu @c fromtar.
 * @param argc Liczba argumentów wiersza poleceń.
 * @param argv Tablica argumentów wiersza poleceń.
 * @return Kod wyjścia: @c 0 sukces, @c 1 błąd, @c 2 nie znaleziono pliku w archiwum.
 */
int main(int argc, char* argv[]) {
    from_tar_index::AltIndexConfig alt_cfg;
    std::vector<std::string> pos_args;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            print_usage(argv[0]);
            return 0;
        }
        if (arg == "--altd") {
            alt_cfg.enabled = true;
            alt_cfg.alt_dir = "/tmp";
        } else if (arg.rfind("--altd=", 0) == 0) {
            alt_cfg.enabled = true;
            alt_cfg.alt_dir = arg.substr(7);
            if (alt_cfg.alt_dir.empty()) {
                alt_cfg.alt_dir = "/tmp";
            }
        } else {
            pos_args.push_back(std::move(arg));
        }
    }

    if (pos_args.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    const std::string& input_archive_path = pos_args[0];
    const std::string second_arg = (pos_args.size() >= 2) ? pos_args[1] : "";
    const std::string third_arg = (pos_args.size() >= 3) ? pos_args[2] : "";

    const bool rebuild_only = (pos_args.size() == 1);
    const bool list_index = (pos_args.size() >= 2 && (second_arg == "--list" || second_arg == "-l"));

    try {
        const std::string effective_tar_path =
                archivetools::prepare_tar_archive(input_archive_path, alt_cfg);
        const std::string index_path = archivetools::default_tar_index_path(effective_tar_path);

        std::vector<archivetools::TarIndexEntry> entries;
        std::string existing_index;
        bool has_index = archivetools::locate_tar_index(index_path, alt_cfg, existing_index);

        if (rebuild_only || !has_index) {
            std::string saved_path;
            std::cerr <<COLOR.WR<< "Buduję indeks dla: "
                      <<COLOR._2<< effective_tar_path
                      <<COLOR.NR<<std::endl;
            entries = archivetools::build_and_save_tar_index(
                    effective_tar_path, index_path, alt_cfg, &saved_path);
            if (rebuild_only) {
                std::cerr <<COLOR.WR<< "Zindeksowano wpisów: "
                          <<COLOR._1<< entries.size()
                          <<COLOR.WR<< " -> " <<COLOR._2<< saved_path
                          <<COLOR.NR<<std::endl;
                return 0;
            }
        } else {
            entries = archivetools::load_tar_index(existing_index, alt_cfg);
        }

        if (list_index) {
            archivetools::print_tar_index_human_readable(entries, std::cout);
            std::cout.flush();
            return 0;
        }

        const archivetools::TarIndexEntry* found =
                archivetools::find_tar_entry(entries, second_arg);
        if (!found) {
            std::cerr <<COLOR.ER<< "Błąd: Nie znaleziono pliku '"
                      <<COLOR._1<< second_arg
                      <<COLOR.ER<< "' w archiwum '" <<COLOR._2<< input_archive_path
                      <<COLOR.NR<<std::endl;
            return 2;
        }

        if (third_arg == "--stdout") {
            archivetools::extract_tar_entry_to_stream(effective_tar_path, *found, std::cout);
            std::cout.flush();
        } else {
            archivetools::extract_tar_entry_to_file(effective_tar_path, *found, third_arg);
        }

        return 0;
    } catch (const std::exception& ex) {
        std::cerr <<COLOR.ER<< "Błąd: "
                  <<COLOR._1<<'['<< ex.what() <<']'
                  <<COLOR.NR<<std::endl;
        return 1;
    }
}


