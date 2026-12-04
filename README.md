# user_local_bin

A small collection of useful Linux utilities for backups, permissions, archive processing, and file indexing.

## Included tools

### Shell tools

- `cd_backup` — copies a directory tree into a timestamped backup folder under `~/backups/`.
- `cd_resque` — tries to recover a disk or block device using GNU `ddrescue`.
- `chmod_r` — recursively changes permissions without disturbing file timestamps.
- `datefixer` — recursively repairs directory timestamps using the newest item in each directory; ignores entries named `label`.
- `archliberator` — finds archives nested inside other archives and extracts them into sibling `<archive>.archs/` directories. Supports ZIP, RAR, 7z, TAR, TGZ, TAR.GZ, TAR.BZ2, TAR.XZ, and ARJ archives.
- `processing` — launches Processing 4.x, optionally with a file path.

### C++ archive tools

The tools in [`archivetools/`](archivetools/) are built with CMake:

- `aindexer` — recursively indexes directories and archive contents into a TSV file.
- `aextractor` — restores files from an indexed TSV list and handles name collisions safely.
- `hashforge` — creates a hash or file-description table from an index.
- `dupminer` — finds duplicate files using a hash table.
- `pl_probe` — detects Polish text encodings and converts data to UTF-8.
- `zip_raw_names` — displays raw ZIP Central Directory filenames for encoding analysis.
- `fromtar` — indexes TAR/TGZ archives and extracts individual files unpacking the whole archive one time only.

For detailed C++ tool documentation, see [`archivetools/README.txt`](archivetools/README.txt).

## Installation

Clone or download this repository, then run the installer with the destination directory where the tools should be installed:

```sh
./install.sh ~/.local/bin
```

The installer copies executable tools from the repository root and `archivetools/` into the destination directory.

It asks whether to build the C++ archive tools. Answer `t`, `y`, or `yes` to run `archivetools/build.sh`, or press Enter to skip the build. Skipping the build leaves the C++ tools unavailable unless they have already been built.

If the destination directory is not already in your `PATH`, the installer prints the line to add to `~/.profile` and instructions for applying the change. `~/.local/bin` is a recommended destination for user-level tools.

To build the C++ tools manually:

```sh
cd archivetools
./build.sh
```

The build requires CMake 3.12 or newer and a C++17 compiler.

## Using the tools

### Shell tools

```sh
cd_backup [directory]
cd_resque <file_name_root> [block_device]
chmod_r [directory] [chmod_options]
datefixer <directory>
archliberator <directory>
processing [file]
```

- `cd_backup` copies the specified directory, or the current directory if no argument is given, into `~/backups/<timestamp>/`. The timestamp is derived from the source directory's modification date.
- `cd_resque` uses GNU `ddrescue` to create an ISO image and a log/map file for a block device. The required name root defines the output file names; the optional block device defaults to `/dev/sda`.
- `chmod_r` recursively applies the given `chmod` mode to the target directory and its contents. Without arguments it uses the current directory and mode `u+w`.
- `datefixer` walks a directory tree from the deepest directories upward and sets each directory's timestamp to that of its newest direct child. It ignores entries named `label`.
- `archliberator` repeatedly scans a directory tree for nested supported archives and extracts each one into a sibling `.archs/` directory.
- `processing` launches `/opt/processing/bin/Processing`. If a file is provided, it passes the file's absolute path to Processing.

### C++ archive tools

```sh
aindexer path/to/directory path/to/index_master.tsv
aextractor file_with_list.tsv archive_base_directory destination_directory
hashforge index_master.tsv hash_type path/to/base_directory
# hash types: tlsh | ssdeep | sha256 | md5 | file
dupminer file_with_hashes [hash_type]
pl_probe [-l|--per-line] [input_file]
zip_raw_names archive.zip [--null]
fromtar [--altd|--altd=<directory>] <archive.tar>
fromtar [--altd|--altd=<directory>] <archive.tar> --list|-l
fromtar [--altd|--altd=<directory>] <archive.tar> <file> [directory|--stdout]
```

Examples:

```sh
# Index a backup directory
 aindexer /data/backups backups.tsv

# Create SHA-256 descriptions and find duplicate files
hashforge backups.tsv sha256 /data/backups
dupminer backups.sha256

# Inspect and analyze raw ZIP filenames
zip_raw_names non_utf8.zip --null | pl_probe -l

# List or extract a single file from a TAR archive
fromtar /data/backup.tar --list
fromtar /data/backup.tar "subdirectory/file.txt" /tmp
fromtar /data/backup.tar "subdirectory/file.txt" --stdout
```

[Przeczytaj po polsku](CZYTAJ_TO.md)

**COFFEE/KAFKA**

* [PayPal](https://www.paypal.com/paypalme/wborkowsk)
  OR
* [Coffee](https://buycoffee.to/adalbertus)
