# MP3 Edit

A small Qt6 desktop app for viewing and editing the ID3 tags and embedded album
art of a single MP3 file, and for cutting parts out of its audio without quality loss. See [SPEC.md](SPEC.md) for the full feature list.

## Building the AppImage

Requires Podman or Docker. Builds inside an Ubuntu 26.04 container so the result
runs on Ubuntu 26.04+ and rolling distros like Arch (anything with glibc ≥ 2.43).

```sh
./scripts/build-appimage.sh
./dist/mp3edit-0.1.0-x86_64.AppImage
```

The AppImage bundles Qt 6.10 and TagLib 2.2 from Ubuntu's packages. It relies on the
host for OpenGL/EGL (`libOpenGL.so.0`, `libEGL.so.1`) and HarfBuzz
(`libharfbuzz.so.0`), which every
desktop install provides.

## Native development build (Arch)

```sh
sudo pacman -S --needed cmake qt6-base qt6-multimedia taglib
cmake -S . -B build
cmake --build build
./build/mp3edit
```

## Tests

`tests/tagdocument_test.cpp` round-trips edits through real MP3 files (text
frames, comments, pictures, ID3v2.3 → v2.4 upgrade, ID3v1 preservation).

```sh
cmake -S . -B build -DMP3EDIT_BUILD_TESTS=ON && cmake --build build
./build/tagdocument_test tagged.mp3 untagged.mp3 image.png
```

Fixtures can be generated with ffmpeg:

```sh
ffmpeg -f lavfi -i "sine=duration=5" -c:a libmp3lame -b:a 192k -map_metadata -1 \
    -write_id3v1 0 -write_xing 0 -id3v2_version 0 untagged.mp3
ffmpeg -f lavfi -i color=c=red:s=300x300 -frames:v 1 cover.jpg
ffmpeg -f lavfi -i color=c=blue:s=200x200 -frames:v 1 image.png
ffmpeg -f lavfi -i "sine=duration=5" -i cover.jpg -map 0:a -map 1:v -c:a libmp3lame -q:a 2 \
    -c:v copy -id3v2_version 3 -write_id3v1 1 -metadata title="Original Title" \
    -metadata artist="Ärtist" -metadata track="3/12" -metadata album="Album" \
    -metadata:s:v comment="Cover (front)" tagged.mp3
```

`tests/mp3audio_test.cpp` checks lossless cutting (joins, tags, damaged input). Its
fixtures need `ffmpeg` and `lame`:

```sh
./tests/make-audio-fixtures.sh build/fixtures
./build/mp3audio_test build/fixtures/*.mp3
```

`tests/audiopanel_test.cpp` drives the Audio tab without a display, and
tests playback at zero volume if there is an audio device:

```sh
QT_QPA_PLATFORM=offscreen ./build/audiopanel_test build/fixtures/vbr.mp3 README.md
QT_SCALE_FACTOR=1.25 QT_QPA_PLATFORM=offscreen ./build/audiopanel_test build/fixtures/vbr.mp3 README.md
```

`tests/cutsaver_test.cpp` checks saving cuts together with tag edits, using the same
files as the tag tests:

```sh
./build/cutsaver_test tagged.mp3 untagged.mp3
```
