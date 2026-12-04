# user_local_bin

Mala kolekcija poleznyh orudij Linux dla tvorjenja rezervnyh kopij, upravjenja pravami dostupa, obrabotky arhivov i indeksovanja fajlov.

## Soderžane orudja

### Orudja oboločky (shell)

- `cd_backup` — kopiruje drěvo katalogov v katalog rezervnoj kopije so časovoju značkoju v `~/backups/`.
- `cd_resque` — probuje vozstanoviti disk ili blokovo ustrojstvo so pomočju GNU `ddrescue`.
- `chmod_r` — rekursivno izměnjaje prava dostupa bez izměny časovoj značky fajlov.
- `datefixer` — rekursivno popravjaje časove značke katalogov na osnově najnovějšego elementa v každom katalogu; propuščaje zapisy so imenem `label`.
- `archliberator` — išče arhivy, vložene v inyh arhivah, i razpakovuje jih v susědne katalogi `<arhiv>.archs/`. Obsługuje arhivy ZIP, RAR, 7z, TAR, TGZ, TAR.GZ, TAR.BZ2, TAR.XZ i ARJ.
- `processing` — zapuščaje Processing 4.x, opcionalno so podanoju putanjeju do fajla.

### Orudja C++ dla arhivov

Orudja iz kataloga [`archivetools/`](archivetools/) budujut se so pomočju CMake:

- `aindexer` — rekursivno indeksuje katalogi i soderžanje arhivov v fajl TSV.
- `aextractor` — vozstanovjaje fajly iz indeksovanogo spiska TSV i bezpečno obsługuje kolizije imen.
- `hashforge` — tvori tablicu hašov (skratov) ili opisov fajlov na osnově indeksa.
- `dupminer` — išče duplikovane fajly so užytjem tablice hašov.
- `pl_probe` — razpoznavaje poljske kodovanja teksta i konvertuje dane v UTF-8.
- `zip_raw_names` — pokazujet syre imena fajlov iz Central Directory arhiva ZIP dla potreb analizy kodovanja.
- `fromtar` — indeksuje arhivy TAR i razpakovuje pojedinačne fajly bez polnogo razpakovanja cělogo arhiva.

Podrobnu dokumentaciju orudij C++ najdeš v [`archivetools/ČITAJ_TO.md`](archivetools/ČITAJ_TO.md) (abo v [`archivetools/README.txt`](archivetools/README.txt)).

## Instalacija

Sklonuj ili pobeři repozitorij, a potom zapusti instalator so ciljevym katalogom, v ktory imajut byti instalovane orudja:

```sh
./install.sh ~/.local/bin
```

Instalator kopiruje izvršne fajly iz glavnogo kataloga repozitorija i iz `archivetools/` v ciljevy katalog.

Instalator zapytaje, či zbudovati orudja C++ dla arhivov. Odpověď `t`, `y` ili `yes`, aby zapustiti `archivetools/build.sh`, ili natisni Enter, aby propustiti kompilaciju. Po propuščenju kompilacije orudja C++ ostanut nedostupne, razvě ako uže byli prědtym zbudovane.

Ako ciljevy katalog ješče ne nahodi se v změnnoj `PATH`, instalator vypiše komandu dla dodanja v `~/.profile` i instrukciju priměnenja izměny. Preporučanym městom instalacije orudij koristnika jest `~/.local/bin`.

Aby zbudovati orudja C++ ručno:

```sh
cd archivetools
./build.sh
```

Kompilacija vymagaje CMake 3.12 ili novějšego i kompilatora, ktory obsługuje C++17.

## Užyvanje orudij

### Orudja oboločky (shell)

```sh
cd_backup [katalog]
cd_resque <korenj_imena_fajla> [blokovo_ustrojstvo]
chmod_r [katalog] [opcije_chmod]
datefixer <katalog>
archliberator <katalog>
processing [fajl]
```

- `cd_backup` kopiruje ukazany katalog ili tekuči katalog, kogda ne podano argumenta, v `~/backups/<časova_značka>/`. Časova značka pohodi iz značke časa modifikacije izhodnogo kataloga.
- `cd_resque` užyvaje GNU `ddrescue` dla tvorjenja obraza ISO i fajla dnevnika/mapy dla blokovogo ustrojstva. Vymagany korenj imena označaje imena izhodnyh fajlov; opcionalno blokovo ustrojstvo po umolčanju jest `/dev/sda`.
- `chmod_r` rekursivno priměnjaje podany režim `chmod` do ciljevogo kataloga i jego soderžanja. Bez argumentov užyvaje tekuči katalog i režim `u+w`.
- `datefixer` prohodi drěvo katalogov od najglubših katalogov vvěrh i nastavjaje časovu značku každogo kataloga na značku časa jego najnovějšego neposrědnogo elementa. Propuščaje zapisy so imenem `label`.
- `archliberator` mnogokratno prětražuje drěvo katalogov v poiskah obsługuvanyh vloženyh arhivov i razpakovuje každy iz njih v susědny katalog `.archs/`.
- `processing` zapuščaje `/opt/processing/bin/Processing`. Ako podano fajl, prědavaje jego bezvzględnu putanju v program Processing.

### Orudja C++ dla arhivov

```sh
aindexer putanja/do/kataloga putanja/do/index_master.tsv
aextractor fajl_so_spiskom.tsv bazovy_katalog_arhiva ciljevy_katalog
hashforge index_master.tsv tip_haša putanja/do/bazovogo_kataloga
# tipy hašov: tlsh | ssdeep | sha256 | md5 | file
dupminer fajl_so_hašami [tip_haša]
pl_probe [-l|--per-line] [vhodny_fajl]
zip_raw_names arhiv.zip [--null]
fromtar [--altd|--altd=<katalog>] <arhiv.tar>
fromtar [--altd|--altd=<katalog>] <arhiv.tar> --list|-l
fromtar [--altd|--altd=<katalog>] <arhiv.tar> <fajl> [katalog|--stdout]
```

Priměry:

```sh
# Indeksuj katalog rezervnoj kopije
aindexer /data/backups backups.tsv

# Tvori opis SHA-256 i najdi duplikovane fajly
hashforge backups.tsv sha256 /data/backups
dupminer backups.sha256

# Prověri i prěanalizuj syre imena fajlov ZIP
zip_raw_names non_utf8.zip --null | pl_probe -l

# Pokaži soderžanje ili razpakuj pojedinačny fajl iz arhiva TAR
fromtar /data/backup.tar --list
fromtar /data/backup.tar "subdirectory/file.txt" /tmp
fromtar /data/backup.tar "subdirectory/file.txt" --stdout
```

[Read in English](README.md) | [Czytaj po polsku](CZYTAJ_TO.md)

**COFFEE/KAFKA**

* [PayPal](https://www.paypal.com/paypalme/wborkowsk)
  ILI
* [Coffee](https://buycoffee.to/adalbertus)
