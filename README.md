# Blood Orca

Blood Orca is a Linux file manager inspired by KDE Dolphin. Its graphical interface is built with Rust and Qt6, and its core and command-line tool are written in Blood.

The project focuses on local file management (no KDE extensions, no KIO).

## Current features

- Icon, Compact, and Details views
- Places sidebar with mounted devices
- Files grouped by modification date
- Split view
- Breadcrumb path bar and editable location bar
- Name filter
- Sort by name, size, type, and date
- Dark mode
- Information panel
- Basic file operations: open, new folder, rename, copy/cut/paste, move to trash, delete permanently, open terminal, and properties
- Navigation shortcuts, including mouse back/forward buttons

## Status

In development. Tabs, thumbnails/previews, drag and drop, inline rename, in-app search, and trash restore/empty in the GUI are not implemented yet.

## Project structure

- `dolphin-blood-gui/` — graphical interface (Rust + Qt6)
- `dolphin-blood/` — core and CLI (Blood)

## Run

```bash
cd dolphin-blood-gui
cargo run --release
