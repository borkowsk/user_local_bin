# user_local_bin

Mała kolekcja przydatnych narzędzi Linux do tworzenia kopii zapasowych, zarządzania uprawnieniami, przetwarzania archiwów i indeksowania plików.

## Zawarte narzędzia

### Narzędzia powłoki

- `cd_backup` — kopiuje drzewo katalogów do katalogu kopii zapasowej z sygnaturą czasu w `~/backups/`.
- `cd_resque` — próbuje odzyskać dysk lub urządzenie blokowe za pomocą GNU `ddrescue`.
- `chmod_r` — rekursywnie zmienia uprawnienia bez zmiany znacznika czasu plików.
- `datefixer` — rekursywnie naprawia znaczniki czasu katalogów na podstawie najnowszego elementu w każdym katalogu; pomija wpisy o nazwie `label`.
- `archliberator` — wyszukuje archiwa zagnieżdżone w innych archiwach i wypakowuje je do sąsiednich katalogów `<archiwum>.archs/`. Obsługuje archiwa ZIP, RAR, 7z, TAR, TGZ, TAR.GZ, TAR.BZ2, TAR.XZ i ARJ.
- `processing` — uruchamia Processing 4.x, opcjonalnie z podaną ścieżką do pliku.

### Narzędzia C++ do archiwów

Narzędzia z katalogu [`archivetools/`](archivetools/) są budowane za pomocą CMake:

- `aindexer` — rekursywnie indeksuje katalogi i zawartość archiwów do pliku TSV.
- `aextractor` — przywraca pliki z indeksowanej listy TSV i bezpiecznie obsługuje kolizje nazw.
- `hashforge` — tworzy tabelę skrótów lub opisów plików na podstawie indeksu.
- `dupminer` — wyszukuje zduplikowane pliki przy użyciu tabeli skrótów.
- `pl_probe` — wykrywa polskie kodowania tekstu i konwertuje dane do UTF-8.
- `zip_raw_names` — wyświetla surowe nazwy plików z Central Directory archiwum ZIP na potrzeby analizy kodowania.
- `fromtar` — indeksuje i rozpakowuje archiwa TAR oraz TGZ. Wypakowuje pojedyncze pliki rozpakowując całe archiwum *.tgz tylko raz, a pliki tar skanując tylko przy tworzeniu indeksu.

Szczegółową dokumentację narzędzi C++ znajdziesz w [`archivetools/README.txt`](archivetools/README.txt).

## Instalacja

Sklonuj lub pobierz repozytorium, a następnie uruchom instalator z katalogiem docelowym, do którego mają zostać zainstalowane narzędzia:

```sh
./install.sh ~/.local/bin
```

Instalator kopiuje pliki wykonywalne z katalogu głównego repozytorium i z `archivetools/` do katalogu docelowego.

Instalator zapyta, czy zbudować narzędzia C++ do archiwów. Odpowiedz `t`, `y` lub `yes`, aby uruchomić `archivetools/build.sh`, albo naciśnij Enter, aby pominąć kompilację. Po pominięciu kompilacji narzędzia C++ pozostaną niedostępne, chyba że zostały już wcześniej zbudowane.

Jeśli katalog docelowy nie znajduje się jeszcze w zmiennej `PATH`, instalator wypisze polecenie do dodania do `~/.profile` oraz instrukcję zastosowania zmiany. Zalecanym miejscem instalacji narzędzi użytkownika jest `~/.local/bin`.

Aby zbudować narzędzia C++ ręcznie:

```sh
cd archivetools
./build.sh
```

Kompilacja wymaga CMake 3.12 lub nowszego oraz kompilatora obsługującego C++17.

## Używanie narzędzi

### Narzędzia powłoki

```sh
cd_backup [katalog]
cd_resque <rdzeń_nazwy_pliku> [urządzenie_blokowe]
chmod_r [katalog] [opcje_chmod]
datefixer <katalog>
archliberator <katalog>
processing [plik]
```

- `cd_backup` kopiuje wskazany katalog lub bieżący katalog, gdy nie podano argumentu, do `~/backups/<sygnatura_czasu>/`. Sygnatura czasu pochodzi ze znacznika czasu modyfikacji katalogu źródłowego.
- `cd_resque` używa GNU `ddrescue` do utworzenia obrazu ISO oraz pliku dziennika/mapy dla urządzenia blokowego. Wymagany rdzeń nazwy określa nazwy plików wynikowych; opcjonalne urządzenie blokowe domyślnie to `/dev/sda`.
- `chmod_r` rekursywnie stosuje podany tryb `chmod` do katalogu docelowego i jego zawartości. Bez argumentów używa bieżącego katalogu i trybu `u+w`.
- `datefixer` przechodzi drzewo katalogów od najgłębszych katalogów w górę i ustawia znacznik czasu każdego katalogu na znacznik czasu jego najnowszego bezpośredniego elementu. Pomija wpisy o nazwie `label`.
- `archliberator` wielokrotnie przeszukuje drzewo katalogów w poszukiwaniu obsługiwanych zagnieżdżonych archiwów i wypakowuje każde z nich do sąsiedniego katalogu `.archs/`.
- `processing` uruchamia `/opt/processing/bin/Processing`. Jeśli podano plik, przekazuje jego bezwzględną ścieżkę do programu Processing.

### Narzędzia C++ do archiwów

```sh
aindexer ścieżka/do/katalogu ścieżka/do/index_master.tsv
aextractor plik_z_listą.tsv katalog_bazowy_archiwum katalog_docelowy
hashforge index_master.tsv typ_skrótu ścieżka/do/katalogu_bazowego
# typy skrótów: tlsh | ssdeep | sha256 | md5 | file
dupminer plik_ze_skrótami [typ_skrótu]
pl_probe [-l|--per-line] [plik_wejściowy]
zip_raw_names archiwum.zip [--null]
fromtar [--altd|--altd=<katalog>] <archiwum.tar>
fromtar [--altd|--altd=<katalog>] <archiwum.tar> --list|-l
fromtar [--altd|--altd=<katalog>] <archiwum.tar> <plik> [katalog|--stdout]
```

Przykłady:

```sh
# Indeksuj katalog kopii zapasowej
 aindexer /data/backups backups.tsv

# Utwórz opis SHA-256 i znajdź zduplikowane pliki
hashforge backups.tsv sha256 /data/backups
dupminer backups.sha256

# Sprawdź i przeanalizuj surowe nazwy plików ZIP
zip_raw_names non_utf8.zip --null | pl_probe -l

# Wyświetl zawartość lub wypakuj pojedynczy plik z archiwum TAR
fromtar /data/backup.tar --list
fromtar /data/backup.tar "subdirectory/file.txt" /tmp
fromtar /data/backup.tar "subdirectory/file.txt" --stdout
```

[Read in English](README.md)

**COFFEE/KAFKA**

* [PayPal](https://www.paypal.com/paypalme/wborkowsk)
  LUB
* [Coffee](https://buycoffee.to/adalbertus)
