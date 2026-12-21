# shared: development

Code used by more than one program of this project: the shell (`../shell`) and the
programs it shows that are our own (`../apps/webapp`, `../apps/visualizer`, `../apps/music`).
Programs built from someone else's source (Jellyfin, Eden) don't use it. Each folder is one
QML module, built as a static library and linked into each program that uses it, laid out
like the shell's topics (`../shell/DEVELOPMENT.md`, Layout). Nothing here knows about any
one program.

| Folder | Module | What |
|---|---|---|
| `app/` | `TvShared.App` | A program's side of being shown by the shell. `OnScreen`: whether gamescope shows the program's window (its `STEAM_GAME` against `GAMESCOPE_FOCUSED_APP`, as the shell's `BaseLayer` does). `ShellClient`: takes Back from the window and asks the shell to take the screen back (`LeaveApp` on the session bus). `useX11InGamescope()` (C++): forces the `xcb` platform inside Gaming Mode. `quitOnTermination()` (C++): SIGTERM/SIGINT from systemd as a normal quit; without it a program that reads the controller never ends, because SDL catches SIGTERM itself. `screenHeight()` and `scaleToScreen(designHeight, appId)` (C++): Qt's scale factor from the X screen's height, the design height, and the user's configured scale multiplier in `~/.config/tvshell/tvshell.conf` (`[display] scale`, or `<appId>Scale`), before the application exists |
| `input/` | `TvShared.Input` | `GamepadInput`: Steam's virtual pad (SDL3) as key events for a window, so the remote, a keyboard and the controller arrive the same way (`../shell/DEVELOPMENT.md`, "Controller and keys"); LB/RB, Y and X, which the remote doesn't have, are signals instead (`shoulderPressed`, `yPressed`, `xPressed`). `FreshKeys`: from the moment a program is shown, nothing until a key is freshly pressed. `HoldOk` (QML): short press (`clicked`) vs hold (`held`, 600 ms) on OK. `SpatialNav` and attached `Nav` (`target`, `container`, `modal`): geometric d-pad navigation for a window — lets lists/grids handle internal keys first, then moves to the visually closest visible target or container item in that direction, carrying a perpendicular axis anchor across wide bars, keeping a reverse trail so unwinding multi-step jumps returns to where you came from, confining search inside `Nav.modal` overlays, and optionally wrapping over the screen edge on fresh presses (`wrapX`/`wrapY`) |
| `ui/` | `TvShared.Ui` | `Theme` (QML singleton): the shared TV colour palette, focus frame, corner radius and page margin used by the shell and its own programs. `Caption`: a box with a little text over whatever is shown. `WrapGrid` (a `GridView`) and `SectionGrid` (a `ListView` of rows with optional section headings): wrapping grids with consistent d-pad navigation — Left and Right continue into the neighbouring row (without wrapping the whole grid) and set `intendedColumn`; Up and Down aim for `intendedColumn`, clamping to a shorter row instead of getting stuck or losing the column; keys past the grid's edges stay unaccepted (`KeyNavigation.AfterItem`) for the enclosing page |

A program on screen that isn't the shell reads the controller itself: the shell reads it
only while it is on screen, because the same virtual pad feeds games. So the web app, music
player and visualizer each have their own `GamepadInput`, enabled while gamescope shows
their window. `FreshKeys` is for a program that is handed the screen while a key is still
held (the OK or YouTube key that opened it): that key's repeats and release would otherwise
act in it.

## Building

A program adds the folder with `add_subdirectory(<path to shared> shared)`, links the
modules it uses (`tvshared_app` / `tvshared_appplugin`, `tvshared_input` /
`tvshared_inputplugin`, `tvshared_ui` / `tvshared_uiplugin`) and imports the QML plugins it
uses in its `main.cpp` (`Q_IMPORT_QML_PLUGIN(TvShared_AppPlugin)`,
`Q_IMPORT_QML_PLUGIN(TvShared_InputPlugin)`, `Q_IMPORT_QML_PLUGIN(TvShared_UiPlugin)`). Its
`build.sh` mounts the whole repository read-only and points CMake at its own folder in it, so
`../shared` is there in the container. Logging categories: `tv.gamepad`, `tv.screen`,
`tv.shell`.
