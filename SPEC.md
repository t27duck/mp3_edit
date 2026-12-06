# MP3 Edit — Specification

A self-contained desktop app for viewing and editing the ID3 tags and embedded
album art of a single MP3 file.

- **Display name:** MP3 Edit
- **Binary / AppImage name:** `mp3edit`

## Platform & build

- C++17, Qt6 Widgets, TagLib 2.x, CMake.
- Distributed as an **x86_64 AppImage** built with linuxdeploy + its Qt plugin.
- AppImage builds run inside an **Ubuntu 24.04 container** (Podman or Docker)
  so the result runs on Ubuntu 24.04+, Ubuntu 26.04, and Arch.
  - Ubuntu 24.04 ships TagLib 1.13, so the container builds TagLib 2.x from
    source and links it statically. Qt 6.4 from the distro is sufficient.
- Native development builds on Arch are supported (`cmake` against system Qt6 + TagLib 2).
- Target desktops: KDE Plasma and GNOME.

## Window layout

### Tag form (left)
| Field        | Frame | Notes |
|--------------|-------|-------|
| Title        | TIT2  | |
| Artist       | TPE1  | |
| Album        | TALB  | |
| Album Artist | TPE2  | |
| Year         | TDRC  | |
| Track / Total| TRCK  | two inputs, stored as `n/total` |
| Disc / Total | TPOS  | two inputs, stored as `n/total` |
| Genre        | TCON  | editable combo box pre-filled with the standard ID3 genre list; numeric genres like `(17)` display as `Rock` |
| Composer     | TCOM  | |
| Comment      | COMM  | multi-line |

- Multi-value frames are displayed joined as `A; B` and saved back as a single string.

### Album art (right)
- Large **front cover** preview, with dimensions, format, and byte size below it.
- Buttons: **Set…** (file picker, JPEG/PNG), **Export…**, **Remove**.
- Below: a list of **other embedded pictures** (APIC frames that are not the
  front cover) with view, export, delete, add, and change-picture-type actions.
- Images are embedded byte-for-byte (no resizing/recompression).
- Warn when an image is larger than ~1 MB or ~1500 px on either side.

### Advanced tab
- Raw table of every ID3v2 frame (ID + value) — view, edit, delete.
- Picture frames are shown but managed via the art panel.

### Info strip (read-only)
- Duration, bitrate, sample rate, channels, CBR/VBR.
- Original ID3v2 version of the file.
- ID3v1 tag contents, if present.

## Behavior

- Open via **File → Open** only; one file at a time.
- **Ctrl+S** saves in place as **ID3v2.4**. Unknown frames are preserved.
- Dirty tracking: window title shows `*` when modified; closing the window or
  opening another file with unsaved changes prompts Save / Discard / Cancel.
- ID3v1 tags are left untouched (shown read-only).

## Out of scope for v1

Batch editing, drag-and-drop, command-line file argument, desktop "Open With"
integration, recent files, revert, online art fetching, image resizing,
preserving file mtime, ARM builds.
