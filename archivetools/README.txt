archivetools/
├── build.sh                  <-- Bash script that controls the command-line build
├── CMakeLists.txt            <-- Build configuration for seven executable programs
├── CZYTAJ_TO.txt             <-- Polish version of this file
├── README.txt                <-- this file
└── src
    ├── a7z_indexer.cpp       <-- Handles listing 7z archives for the `aindexer` tool
    ├── arch_extractor.cpp    <-- Shared function for extracting files from archives
    ├── dupl_miner_main.cpp   <-- Entry point for `dupminer`: groups duplicate files by hash
    ├── encprobe_pl_main.cpp  <-- Entry point for `pl_probe`: detects text encoding and converts to UTF-8
    ├── extractor_main.cpp    <-- Entry point for `aextractor`: restores files from a TSV list
    ├── file_types.cpp        <-- Detects file and archive types (ZIP, RAR, TAR, TGZ, 7Z)
    ├── from_tar.cpp          <-- Builds a TAR index and extracts data using seek
    ├── from_tar.hpp          <-- Declarations for the fast TAR indexing and extraction API
    ├── from_tar_index.hpp    <-- Handles alternate TAR index locations and saving the index
    ├── from_tar_main.cpp     <-- Entry point for `fromtar`
    ├── hash_forge.hpp        <-- Shared declarations and helper functions used by `hashforge`
    ├── hash_forge_main.cpp   <-- Entry point for `hashforge`: creates hash tables and file descriptions
    ├── hasher.cpp            <-- Helper module; currently a lightweight SHA-256 implementation description
    ├── indexer.hpp           <-- Shared declarations and definitions for the indexing module
    ├── indexer_main.cpp      <-- Entry point for `aindexer`: indexes directories and archives
    ├── polish_encoding.hpp   <-- Detects Polish encodings and converts raw data to UTF-8
    ├── rar_indexer.cpp       <-- Handles listing RAR archives for the `aindexer` tool
    ├── system_with_guard.cpp <-- Safely executes system commands and handles pipe errors
    ├── tar_indexer.cpp       <-- Handles listing TAR/TGZ archives for the `aindexer` tool
    ├── term_colors.h         <-- Definitions for terminal message colors
    ├── tool_funcs.cpp        <-- Shared utility functions, e.g. checking for tools and quoting filenames
    ├── trim.hpp              <-- Utility for trimming whitespace from the beginning and end of text
    ├── zip_indexer.cpp       <-- Handles listing ZIP archives for the `aindexer` tool
    └── zip_raw_names_main.cpp <-- Entry point for `zip_raw_names`: outputs raw names from a ZIP Central Directory

PROGRAMS:
  aindexer       Recursively indexes a directory and outputs a TSV with the columns:
                 SIZE, MODIFICATION_DATE, TYPE, RELATIVE_PATH. The contents of ZIP/RAR/TAR/7Z
                 archives are appended as additional rows, with names separated by //.

  aextractor     Restores data from a TSV list. Preserves modification dates, sorts entries
                 chronologically, and skips files that already exist with the same size and timestamp.
                 If a filename collision occurs, suffixes are added: (001), (002), etc.

  hashforge      Creates a hash/description file from a TSV index and a base directory.
                 Supported types: tlsh, ssdeep, sha256, md5, file.

  dupminer       Finds and groups duplicates based on a hash file. The output is written to
                 a file with the extension .<hash_type>.dup.

  pl_probe       Detects Polish encodings in raw data and outputs the result as UTF-8.
                 By default, reads from stdin or a file; -l/--per-line analyzes each line separately.

  zip_raw_names  Outputs the raw bytes of filenames stored in a ZIP archive's Central Directory.
                 Useful before recoding when analyzing names encoded with a non-UTF-8 encoding.

  fromtar        Builds a TAR index, lists its contents, or extracts a specified file without
                 fully unpacking the archive. Supports --altd/--altd=<directory>.

USAGE:
aindexer      path/to/directory path/to/index_master.tsv

aextractor    file_with_list.tsv archive_base_directory destination_directory

hashforge     index_master.tsv hash_type path/to/base_directory
              types: tlsh | ssdeep | sha256 | md5 | file

dupminer      file_with_hashes [hash_type]

pl_probe      [-l|--per-line] [input_file]

zip_raw_names <archive.zip> [--null]

fromtar      [--altd|--altd=<directory>] <archive.tar>
fromtar      [--altd|--altd=<directory>] <archive.tar> --list|-l
fromtar      [--altd|--altd=<directory>] <archive.tar> <file> [directory|--stdout]

EXAMPLES:
aindexer /data/backups backups.tsv

hashforge backups.tsv sha256 /data/backups

dupminer backups.sha256

zip_raw_names non_utf8.zip --null | pl_probe -l

fromtar /data/backup.tar --list
fromtar /data/backup.tar "subdirectory/file.txt" /tmp
fromtar /data/backup.tar "subdirectory/file.txt" --stdout

BUILD:
./build.sh

After compilation, CMake copies the executables from the build directory to the archivetools directory:
aindexer, aextractor, hashforge, dupminer, pl_probe, zip_raw_names, and fromtar.
