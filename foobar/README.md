# Remote Music Favourites (foobar2000 component)

Favourite the playing song or album in foobar2000 with one click. No account needed.

- **Playback menu**: "Favourite playing song" and "Favourite playing album". Give them a keyboard shortcut in Preferences > Keyboard Shortcuts.
- **Right-click menu**: "Favourite song" and "Favourite album" for the selected tracks.
- **Columns UI toolbar**: add the same two commands to a Buttons toolbar and they get an icon, shown pressed while the playing track is a favourite.

Using a command again removes the favourite.

## Where favourites are kept

In two ordinary playlists, "♥ Songs" and "♥ Albums" ("♥ 歌曲" and "♥ 专辑" in a Chinese foobar2000; both names are always recognised). Nothing is written to your music files, and tracks without tags, web tracks, cue sheets and ISO tracks all work. Deleting a track from the playlist by hand removes the favourite; renaming the playlist to something else makes the component start a new one.

An album is a folder plus album tag. Favouriting one adds all its tracks, taken from the playlist that holds most of them. Without an album tag the folder counts as the album, up to 200 tracks; a bigger one is taken for a folder of unrelated tracks and left alone.

## Build

GitHub Actions builds it (`.github/workflows/foobar-component.yml`) for 32-bit and 64-bit foobar2000 2.0 or later. To build it yourself, put the [foobar2000 SDK](https://www.foobar2000.org/SDK) in `foobar/sdk` and the [Columns UI SDK](https://github.com/reupen/columns_ui-sdk) in `foobar/sdk/columns_ui-sdk`, then:

```bash
cmake -S foobar -B foobar/build/Win32 -A Win32
```

```bash
cmake --build foobar/build/Win32 --config Release
```
