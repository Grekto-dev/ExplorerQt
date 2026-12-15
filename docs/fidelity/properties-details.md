# Properties > Details by file type

The Details tab of the Properties window lists different rows for each kind of file, as Windows 11 does: a photo shows its camera and
GPS data, a video its frame size and frame rate, a song its album and bit rate, a font its embedding rights. The lists, their order and
the value formats were measured on a Windows 11 pt-BR VM (2026-12-14) with fixtures of known content; English labels are the Windows
en-US names of the same properties (INFERRED: the VM is pt-BR).

Code: `pcmanfm/explorerfiledetails.{h,cpp}` (lists, extractors, worker), `pcmanfm/explorerproperties.cpp` (`buildDetails`,
`applyDetailValues`). Test: `tests/properties/tst_filedetails.cpp` (CTest `properties-filedetails`).

## How Windows decides the rows (MEASURED)

* The rows are the type's `System.PropList.FullDetails` list, in its order, split into groups (Description, Origin, Image, Camera,
  Advanced photo, GPS, Media, Audio, Video, Content, File). Windows picks the list by the extension's property handler; so does ExplorerQt
  (`kindFor`).
* An entry marked `*` in that list is hidden while it has no value (People, the GPS rows, the availability rows of a plain file); every
  other entry is shown even when empty (e.g. Compression, Max aperture, Flash energy on a photo without them).
* A group whose rows are all hidden is not shown.
* Types without a handler on a stock Windows 11 (txt, svg, pdf, docx/xlsx/pptx/odt without Office) show only the File group: Name, Type,
  Folder path, Size, Date created, Date modified, Attributes, Owner, Computer.
* A font shows only Description (no File group); a ZIP shows Description with Name/Type/Size; EXE/DLL show the version-resource rows.
* A corrupt file keeps its type's list with empty values; the File group is still filled.
* Several files selected: Windows shows General + Details; the rows are those every file's list has, in the first list's order;
  different values show "(multiple values)", Size is the sum, dates are the latest, Item type joins the distinct types with "; ".

## Lists per type

| Type (extensions) | Groups, in order | Status |
|---|---|---|
| Photo (jpg, jpeg, jfif, tif, tiff, webp, heic, heif, avif, dng, jxr) | Description, Origin, Image, Camera, Advanced photo, GPS, File | MEASURED (jpg, tif, webp); others INFERRED (same handler family) |
| PNG | the photo list without Subject | MEASURED |
| GIF, BMP, ICO | Image (Dimensions, Width, Height, Bit depth), File | MEASURED (gif, bmp); ico INFERRED |
| Video (mp4, m4v, mov, mkv, webm, wmv, 3gp, ts, mpg, ogv) | Description, Video, Audio, Media, Origin, Content, File | MEASURED (mp4, mov, mkv, webm) |
| AVI | shorter Description/Origin/Content, Video, Audio, Media, File | MEASURED |
| MP3 | Description, Media, Audio, Origin, Content, File | MEASURED |
| FLAC | as MP3 plus Date released, Audio with Bit rate only | MEASURED |
| M4A, WMA, AAC | Description, Media, Audio, Origin, Content, File | MEASURED (m4a, wma) |
| WAV | Description, Media, Audio (+ Audio sample size), Origin, Content, File | MEASURED |
| OGG | Media, Video, Audio, File | MEASURED |
| Opus | Media, Audio, File | MEASURED |
| TTF, OTF, TTC | Description only | MEASURED (ttf) |
| EXE, DLL, MSI, SYS | Description (version resource rows) | MEASURED (exe, dll); values not extracted (PE resources are not parsed) |
| ZIP | Description: Name, Type, Size | MEASURED |
| PDF, DOCX/XLSX/PPTX, ODT/ODS/ODP | File group, plus Description/Origin/Content rows that are all `*` (shown only when the file states them) | File group MEASURED; the extra rows are the Office handler's list, INFERRED (no Office on the VM) |
| Everything else (txt, svg...) | File | MEASURED |

## Value formats (MEASURED, pt-BR; numbers keep the dot Windows prints)

Dimensions `1600 x 1200`; Width `1600 pixels`; resolution `300 dpi`; Bit depth `24` (GIF 8); Resolution unit `2`; Color representation
`sRGB`; TIFF compression `Uncompressed` and photometric `RGB`; Date taken = short date and time; F-stop `f/5.6`; Exposure time `1/250 sec.`;
ISO `ISO-400`; Exposure bias `-0.3 step`; Focal length `35 mm`; Subject distance `1.5 M`; metering 5 = Pattern; flash 16 = No flash,
compulsory; contrast/saturation/sharpness 0 = Normal; exposure program 3 = Aperture priority; white balance 0 = Auto; EXIF version `0230`;
GPS `deg; min; sec` and altitude in metres; Length `00:01:23`; Bit rate `128kbps`; Channels `2 (stereo)` / `1 (mono)`; Audio sample rate
`44.100 kHz`; Audio sample size `16 bit`; Frame width/height `1280`; Frame rate `29.97 frames/second`; Data rate and Total bitrate in kbps;
Protected `No` for the Media Foundation types; Rating = five stars (empty); Attributes `A` on Windows, here `R`/`H` (read-only, dot-name)
or empty; Computer `<host> (this PC)`.

Differences kept on purpose: GPS seconds are printed rounded (Windows prints the raw double, e.g. `12.339999999996536`); Owner is the
Linux user name; dates follow the app's short format.

## Where the values come from

All extraction runs on ONE detached worker thread per dialog (nice 10): the tab opens at once with the File rows (from `statx`), the
type rows arrive later. Closing the dialog cancels the run (a running tool is killed within a 20 ms slice); no result reaches a dialog
that is gone. Local files only: files on a network/FUSE filesystem (cifs, smb, nfs, fuse, 9p) and remote URIs get the File rows only.
Over 64 selected files, no type extraction.

| Source | Used for | Notes |
|---|---|---|
| own JPEG/TIFF/EXIF reader (first 256 KB) | photo rows, Camera, Advanced photo, GPS | bounded IFD walk (1024 entries max), every offset checked |
| PNG/GIF/BMP/WebP headers + `QImageReader::size()` | dimensions, bit depth, dpi | never decodes pixels (the previous tab decoded the whole picture on the GUI thread) |
| own MP4/MOV/M4A (`moov`: mvhd, tkhd, mdhd, stts, stsd), Matroska/WebM (EBML head), MP3 (frame header + Xing/Info/VBRI), FLAC (STREAMINFO), Ogg Vorbis/Opus (id header + last page), WAV (RIFF) parsers | Length, Frame width/height, Frame rate, Channels, Audio sample rate (and the bit rate of MP3/FLAC/WAV) | work without any tool; at most 16 MB of an MP4 `moov`, 256 KB of a Matroska head, 64 KB of an Ogg tail |
| `ffprobe` (package ffmpeg, **Suggests**) | everything above plus the bit rates of video, the tags (title, artist, album, year, track, genre, composer...) | argv, no shell, 4 s timeout, 512 KB output cap; absent: the own parsers' rows only |
| `pdfinfo` (poppler-utils, Recommends) | PDF title, subject, authors, keywords, program, dates, pages | absent: File group only |

The two programs are looked up in `PATH` again at every opening of a Properties dialog (`ExplorerFileDetails::Run::start` ->
`forgetResolvedTools`; the lookup itself runs on the worker thread, at most once per tool and opening): installing ffmpeg or poppler-utils
while the app runs takes effect at the next opening, no restart. Until 0.3.5 the first answer was kept for the life of the process.
Measured cost of the repeated lookup: see `properties-filedetails` (`aToolInstalledWhileRunningIsUsedAtTheNextOpening` prints it).
| `docProps/core.xml` + `app.xml` (OOXML), `meta.xml` (ODF) via QZipReader | title, subject, tags, comments, authors, last saved by, revision, program, company, dates, pages/words/characters/lines/paragraphs/slides/notes | a part over 1 MB is not inflated |
| TrueType/OpenType `name` + `OS/2` tables | font title, company, version, copyright, trademarks, description, license, embeddability | |

Cost measured on one core (`taskset -c 0`, Debug build, CPU time of the GUI thread, best of 3, `guiThreadCostOfBigFiles`): opening
Properties of a 4K JPEG costs 0.8 ms more than a text file (10.0 vs 9.2 ms) and of a 1 GB MP4 1.2 ms more; the values of the 1 GB MP4
arrive about 56 ms after the dialog opened (ffprobe). The old tab decoded the 4K JPEG on the GUI thread: +33 ms.

## Not done

* Editing values (Windows lets the user edit title, tags, rating, camera fields...): the rows are read-only.
* "Remove Properties and Personal Information" (the link under the list and its dialog) is not offered.
* EXE/DLL version resources are not read (the rows stay empty).
* People (photo tags) and Image ID beyond the EXIF tag are not read.
