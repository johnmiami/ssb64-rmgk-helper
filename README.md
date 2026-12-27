# SSB64 Online crossplay helper (RMG-K)

This is [RMG-K](https://github.com/Jay-Day/RMG-K) (Rosalie's Mupen GUI - Kaillera,
GPL-3.0) with a small bridge added, so that SSB64 Online can use it as its
crossplay match helper.

SSB64 Online is a separate program. It shows RMG-K's rollback lobby in its
own screens and starts this program hidden (`--ssb64-helper <port>`) to play
the matches. Everything on RMG-K's side (the lobby connection, the direct
connections to the other players, the pre-match sync, the emulator and its
GekkoNet rollback) is RMG-K's own code, unchanged.

## What's changed from RMG-K

The first commit is RMG-K as published (Jay-Day/RMG-K commit `3049fc46`),
except for nine files RMG-K tracks that a `.gitignore` inside its tree kept
out of that commit; the third commit adds them, unchanged. With those, the
code is RMG-K's exactly, and the second commit holds every change:

- `Source/RMG/UserInterface/Ssb64Bridge.{hpp,cpp}` (new): the bridge. It
  connects to SSB64 Online on 127.0.0.1, speaks one JSON object per line
  (the header lists every message), calls into RMG-K's lobby (connect, join,
  leave) and reports what it does. While a match plays, RMG-K's window sits
  frameless over the game's window.
- `main.cpp`: the hidden options `--ssb64-helper <port>` and
  `--ssb64-rom-dir <path>`; in that mode nothing shows until a match plays.
- `MainWindow.{hpp,cpp}`: starts the bridge, and tells it when a game starts
  and ends.
- `RollbackLobbyDialog.{hpp,cpp}`: four small public calls for the bridge
  (its lobby client, connect, join, leave).
- `Source/RMG/CMakeLists.txt`: builds the bridge.
- `.github/workflows`: only the Windows build of the helper
  (`ssb64-helper.yml`), RMG-K's own steps with angrylion, the updater and
  voice recognition off, on the lobby RMG-K players use.

## License

GPL-3.0, as RMG-K ([LICENSE](LICENSE)). The bridge is GPL-3.0 too. RMG-K's own
README is [RMG-K-README.md](RMG-K-README.md).
