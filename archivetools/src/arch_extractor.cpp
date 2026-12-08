/// @file
/// @brief Wypakowywanie pliku z archiwum.
/// @author GEMINI, under the supervision of W. T. Borkowski
/// @date 2026-12-06 (last modification)

#include "term_colors.h"
#include "hash_forge.hpp"

#include <string>
#include <filesystem>
#include <random>
#include <cstdlib>
#include <algorithm>
#include <iostream>
#include <fstream>

namespace fs = std::filesystem;

extern unsigned TIME_LIMIT;

/// Pomocnicza funkcja generująca losowy prefiks na wypadek kolizji nazw pliku.
inline std::string generate_random_prefix() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(1000, 9999);
    return std::to_string(dis(gen)) + "_";
}

/// Sprawdza plik, na który skierowano wyjście błędów w kwestii pytania o hasło.
bool err_contains_password_prompt(const std::string& err_file)
{
    std::error_code ec;
    if (!fs::exists(err_file, ec) || fs::file_size(err_file, ec) == 0) {
        return false;
    }

    std::ifstream in(err_file);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string lower = content;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    return lower.find("password") != std::string::npos ||
           lower.find("hasło") != std::string::npos ||
           lower.find("enter password") != std::string::npos ||
           lower.find("encrypted") != std::string::npos;
}

/// Funkcja ekstrahująca plik z archiwum.
/// Przyjmuje ścieżkę z indeksu (np. "dir/file.txt" lub "archive.zip//file.txt")
/// , katalog bazowy archiwów oraz katalog docelowy.
fs::path prepare_file_for_hashing(const std::string& entry_path_str,
                                  const fs::path& base_dir,
                                  const fs::path& target_dir,
                                  long& elapsed_time,
                                  bool& do_not_del_returned
                                  )
{
    size_t separator_pos = entry_path_str.find("//");

    fs::path filename_to_use;
    bool is_archive_item = (separator_pos != std::string::npos);

    if (is_archive_item)
    {
        std::string internal_path = entry_path_str.substr(separator_pos + 2);
        filename_to_use = fs::path(internal_path).filename();
    } else {
        filename_to_use = fs::path(entry_path_str).filename();
    }

    // Ustalanie ścieżki docelowej – jeśli plik już istnieje, dodajemy losowy prefiks
    fs::path dest_path = target_dir / filename_to_use;
    if (fs::exists(dest_path)) {
        dest_path = target_dir / (generate_random_prefix() + filename_to_use.string());
    }

    // Przypadek 1: Zwykły plik
    if (!is_archive_item)
    {
        fs::path src_path = base_dir / entry_path_str; // kopiujemy do katalogu roboczego, by zachować jednolity obieg. Dziwne marnotrawstwo...
//        std::error_code ec;
//        if (fs::exists(src_path))
//        {
//           fs::copy_file(src_path, dest_path, fs::copy_options::overwrite_existing, ec);
//           if(ec)
//           {
//               std::cerr<<COLOR.ER<<"Nieudane kopiowanie do katalogu tymczasowego: "<<COLOR._2<<ec.message()<<std::endl
//                        <<COLOR._3<<src_path
//                        <<COLOR.ER<<" --> "<<COLOR._2<<dest_path
//                        <<COLOR.NR<<std::endl;
//               return {""}
//           }
//        }
//      return dest_path;
        //std::cout<<"Zwykły plik:'"<<dest_path<<"'"<<std::endl;
        do_not_del_returned=true;
        return src_path;
    }

    //std::cout<<"Plik do wypakowania:'"<<dest_path<<"'"<<std::endl;

    // Przypadek 2: Plik wewnątrz archiwum – wydobycie za pomocą narzędzia CLI na stdout
    std::string archive_rel = entry_path_str.substr(0, separator_pos);

    std::string internal_path = entry_path_str.substr(separator_pos + 2);

    fs::path full_archive_path = base_dir / archive_rel;

    std::string filename_lower = full_archive_path.filename().string();
    std::transform(filename_lower.begin(), filename_lower.end(), filename_lower.begin(), ::tolower);

    std::string ext = full_archive_path.extension().string();

    // Generowanie unikalnej nazwy pliku błędów dla PONIŻSZEGO WYWOŁANIA procesu rozpakowującego.
    fs::path error_log_path = "/tmp" + make_uniq_name("extraction_err_","txt",false);

    std::string cmd;
    //program from tar z tego samego pakietu radzi sobie z plikami tgz
    if (
               filename_lower.find(".tar.gz") != std::string::npos
            || filename_lower.find(".tgz") != std::string::npos
            || filename_lower.find(".TGZ") != std::string::npos )
    {
        //cmd = "tar -O -xzf " + shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
        //cmd = "fromtar --altd=" + shell_quote(full_archive_path.string()) + ".archs/ " +  shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " --stdout > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
        cmd = "fromtar --altd " + shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " --stdout > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
    } else if (
               ext == ".tar"
            || ext == ".TAR"
            || ext == ".TaR"
            || ext == ".Tar") {
        //cmd = "tar -O -xf " +  shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
        cmd = "fromtar --altd " + shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " --stdout > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
    } else if (
               ext == ".zip"
            || ext == ".ZIP"
            || ext == ".ZiP"
            || ext == ".Zip") {
        cmd = "unzip -p " +       shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
    } else if (
               ext == ".rar"
            || ext == ".RAR"
            || ext == ".RaR"
            || ext == ".Rar") {
        cmd = "unrar p -inul "+   shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
    } else if (
               ext == ".7z"
            || ext == ".7Z") {
        cmd = "7z e -so " +       shell_quote(full_archive_path.string()) + " " + shell_quote(internal_path) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());
    } else if (
               ext == ".gz"
            || ext == ".Gz"
            || ext == ".gZ" ) { //Pliki gz zawierające coś innego niż tar, bo te rozpatrzono już wcześniej.
        cmd = "gzip -dc " +       shell_quote(full_archive_path.string()) + " > " + shell_quote(dest_path.string()) + " 2> " + shell_quote(error_log_path.string());  // --- wypakowywanie zawartości jedynego pliku w pliku gz
    }

    bool fail=false;
    if (!cmd.empty()) {
        constexpr uintmax_t HundredMB=100*1024*1024;
        auto arch_len=fs::file_size(full_archive_path);
        auto WAIT_TIME=arch_len/HundredMB+1;
        WAIT_TIME*=TIME_LIMIT;

        auto ret_code=system_with_guard(cmd,WAIT_TIME,elapsed_time, error_log_path, err_contains_password_prompt, "Hashforge");
        if(ret_code < 0) {
            std::cerr << COLOR.ER << "Nie udało się wypakować pliku '" << COLOR._2 << entry_path_str << COLOR.ER << "'"
                      << COLOR._1 << "Rcode=" << ret_code
                      << COLOR.NR << std::endl; fail=true;
        }
        if(elapsed_time>15){
            std::cerr<< COLOR.WR << "Podejrzanie długie wypakowywanie: '" << COLOR._2 << entry_path_str <<COLOR.WR<<"'"<< COLOR.NR <<std::endl;
        }
        when_pipe_errors_logged(error_log_path.string(),entry_path_str,ext.c_str()+1); //To nie odróżnia ostrzeżeń od błędów, więc się nie da...
        std::error_code ec;
        fs::remove(error_log_path, ec);
        if(ec)
        {
            std::cerr<<COLOR.ER<<"fs::remove "<<COLOR._2<<error_log_path.string()
                     <<COLOR.ER<<" zwróciło błąd '"<<COLOR._1<<ec.message()<<COLOR.ER<<"'"<<COLOR.NR<<std::endl;
        }
    }
    else
    {
        std::cerr<<COLOR.ER<<"Nie mogę stworzyć polecenia wypakowującego dla '"
                 <<COLOR._2<<entry_path_str
                 <<COLOR.ER<<"'. Prawdopodobnie nieobsługiwany typ archiwum."<<std::endl;
    }

    do_not_del_returned=false;
    return !fail?dest_path:"";
}
