# EPUB Edit

![EPUB Edit showing the metadata and cover of a sample book](docs/screenshot.png)

EPUB Edit is a native Linux rebuild of
[EPUB Metadata Editor](https://github.com/benchen71/epub-metadata-editor) by
Ben Chenoweth, made for [Omarchy](https://omarchy.org). It is a single-window
Qt Quick tool: open an EPUB, fix its metadata and cover, and save a new copy.
The book you opened is never changed.

## What it does

- Reads EPUB 2 and EPUB 3 packages.
- Edits the title, title sort name, authors (name, file-as, MARC role), series
  and series index, description, publisher, date, language, subjects, type,
  format, identifier, and source.
- Shows the cover and lets you choose, replace, or remove it.
- Keeps unknown OPF metadata, the manifest, spine, guide, and every other
  archive entry intact. The saved package keeps `mimetype` first and stored,
  and the new file is written atomically.
- Undo and redo across committed edits, including cover changes.
- Follows the Omarchy theme and language live, including light themes,
  Hyprland window rounding, and right-to-left layouts.
- Speaks English and Danish. Other Omarchy languages fall back to English.
- Opens files from the desktop portal, drag and drop, or a path on the command
  line. A copy can only be saved to a different path, never over the original.

## Not in this version

The Windows tool also has batch edits across many files, a table-of-contents
viewer, a raw XHTML/OPF editor, an external reader launcher, and cover
"fix" tools. This rebuild leaves those out on purpose so the first version
does one job well.

## Keyboard

| Keys | Action |
| --- | --- |
| `Ctrl+O` | Open an EPUB |
| `Ctrl+S` | Save a copy |
| `Ctrl+Z` | Undo the last change |
| `Ctrl+Shift+Z` | Redo the last change |
| `F1` or `Ctrl+?` | Show or hide shortcuts |
| `Ctrl+W` | Close the window |
| `Ctrl+Q` | Quit |

Closing, opening another book, or quitting with unsaved edits asks first.
Escape or a click outside that question cancels it and keeps your edits.

## Build and run

On Arch or Omarchy, install the build dependencies:

```bash
omarchy-pkg-add base-devel cmake pkgconf qt6-base qt6-declarative qt6-svg qt6-wayland libzip
```

Then build, test, and run:

```bash
bin/build
bin/test
./build/epubedit
./build/epubedit ~/Books/example.epub
```

Install it for the current user so it appears in the app launcher:

```bash
cmake --install build --prefix ~/.local
```

`bin/test` runs the Qt tests offscreen. They cover EPUB 2 and 3 reading,
metadata and cover round trips, untouched archive entries and originals,
validation, backend undo/redo and save wiring, the theme and language
followers, the English and Danish catalogs, and the real window with keyboard
and dialog checks.

## How metadata is written

- EPUB 2: title sort and creator sort/role use `opf:file-as` and `opf:role`;
  series uses the `calibre:series` and `calibre:series_index` metas.
- EPUB 3: title sort, creator sort, and role use `meta refines` entries;
  series uses `belongs-to-collection`, `collection-type`, and `group-position`.
  Calibre-compatible series metas are also written so older library tools read
  them.
- Authors are rewritten as a block, so old refinements cannot be left pointing
  at removed creators.
- A missing `mimetype` is added on save. A cover added to a book without one
  gets a new manifest item and `cover-image` marker; removing a cover removes
  its manifest item and cover markers.

## Package

The application package belongs in
[omacom/omarchy-pkgs](https://github.com/omacom/omarchy-pkgs), not in this
repository. Once a GitHub release exists, the recipe builds from the release
tarball and installs the same files as `cmake --install`.

## License and credits

EPUB Edit is free software under the GNU General Public License, version 3 or
later (see `LICENSE`). It is an independent native rebuild of EPUB Metadata
Editor by Ben Chenoweth, which is also GPLv3; no Windows or Visual Basic code
is used here.

The Omarchy build and desktop starter files are from the Omarchy app templates
by David Heinemeier Hansson (MIT). The XDG desktop portal file picker is
adapted from Omacut's `portalfilepicker` (MIT).
