# MP3 Edit — Specification

A self-contained desktop app for viewing and editing the ID3 tags and embedded
album art of a single MP3 file, and for losslessly cutting parts out of its audio
(the Audio tab).

- **Display name:** MP3 Edit
- **Binary / AppImage name:** `mp3edit`

## Platform & build

- C++17, Qt 6.10+ Widgets, TagLib 2.x, CMake.
- Distributed as an **x86_64 AppImage** built with linuxdeploy + its Qt plugin.
- AppImage builds run inside an **Ubuntu 26.04 container** (Podman or Docker)
  so the result runs on Ubuntu 26.04+ and Arch (requires glibc ≥ 2.43).
  - Qt 6.10 and TagLib 2.2 come from the Ubuntu packages and are bundled by linuxdeploy.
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

### Audio tab
- **Waveform** of the whole file with a time ruler, zoom, and horizontal scroll.
  Decoding starts when the tab is first opened and runs in the background with a progress indicator; the tag form stays usable.
- **Selection** by dragging on the waveform, adjustable by its edges or by typing
  start/end times. Edges snap to MP3 frame boundaries (about 26 ms at 44.1 kHz), and
  to the playhead when dragged close to it.
- **Playback:** play/pause, stop, click to move the playhead, and play selection.
  The playhead can also be dragged by its arrow or along the time ruler; if playing,
  playback continues from where it is dropped.
  Playback skips removed parts, so it previews the result, and cuts made while playing
  take effect right away. The playhead returns to where it started at the end or on stop.
- **Editing:** **Remove selection**, **Keep only selection**, **Undo**, **Redo**.
  Removed parts stay visible but dimmed; the original and resulting durations are shown.
- At least one audio frame must remain.

### Info strip (read-only)
- Duration, bitrate, sample rate, channels, CBR/VBR.
- Original ID3v2 version of the file.
- ID3v1 tag contents, if present.

## Behavior

- Open via **File → Open** only; one file at a time.
- **Ctrl+S** saves in place as **ID3v2.4** (with cuts pending, see below). Unknown frames are preserved.
- Dirty tracking: window title shows `*` when modified; closing the window or
  opening another file with unsaved changes prompts Save / Discard / Cancel.
- ID3v1 tags are left untouched (shown read-only).

## Audio cutting

- **Lossless, cut-only:** whole MP3 frames are dropped; audio is never re-encoded.
- **Edit model:** cuts are a list of removed frame ranges held in memory. The file
  is untouched until save. Undo/redo covers cuts only, not tag edits.
- **Joins:** a frame may depend on data in earlier frames (the bit reservoir). The
  writer must keep that data available to the first frame after a cut, so that joins
  decode without errors or audible glitches caused by missing data. An abrupt change
  in the audio itself may still be audible, as there are no crossfades.
  Where the data doesn't fit, a frame next to the join is moved to a higher bitrate
  (same audio, slightly larger file). If that isn't possible either, which is rare,
  one silent frame (about 26 ms at 44.1 kHz) is inserted at the join.
- **Xing/Info/VBRI header:** replaced with a Xing/Info header matching the new
  frame count, size, and seek table. LAME encoder delay/padding is kept only where
  the original start/end remain. ReplayGain values in tags are left alone.
- **Tags:** pending tag and art edits are saved along with the cuts. ID3v1 and APE
  tags are carried over unchanged. `TLEN` is updated if present. If the file has
  time-based frames (`CHAP`, `CTOC`, `SYLT`, `ETCO`, and similar), warn before saving
  that they will no longer line up; they are not adjusted.
- **Saving:**
  - Tag-only edits save in place with Ctrl+S, as today.
  - With cuts pending, Ctrl+S opens **Save As**, suggesting `<name> (edited).mp3`.
    Choosing the original file is allowed after an extra confirmation.
  - The complete output is read back and checked in memory, written to a temporary
    file in the destination folder, then replaces the destination atomically.
    A failure leaves the original intact.
  - After saving, the new file becomes the open document and undo history is cleared.
- **Dirty tracking** includes cuts, with the same Save / Discard / Cancel prompt.
- **Unsupported input:** if the audio can't be parsed reliably (free-format or
  damaged streams), the Audio tab is disabled with a reason; tag editing still works.
- **Dependencies:** minimp3 (vendored, decode only) and Qt Multimedia's `QAudioSink`
  for output. `QMediaPlayer` and its FFmpeg backend are not used. The AppImage build
  leaves out Qt's FFmpeg plugin, which would triple its size.
- **Tests:** CBR, VBR, mono, and MPEG-2 fixtures, with cuts at the start, middle,
  and end, plus multiple cuts. Check frame count, duration, clean decoding across joins,
  decoded audio matching the source away from joins, and preserved tags.

## Out of scope for v1

Batch editing, drag-and-drop, command-line file argument, desktop "Open With"
integration, recent files, revert, online art fetching, image resizing,
preserving file mtime, ARM builds.

For the Audio tab: re-encoding, fades/crossfades, volume changes, effects,
sample-accurate cuts, inserting or rearranging audio, multiple tracks, recording.
