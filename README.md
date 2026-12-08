# NoteFlare

A keyboard-first desktop client for [NoteFlare](https://github.com/homielab/noteflare),
built with Qt Quick for [Omarchy](https://omarchy.org). Notes are encrypted
on your machine before they reach the server, so the client — not the web app —
is where the keys live.

![The bento board, with every note as a tinted tile](docs/board.png)

## Features

- **Client-side encryption.** Argon2id derives a key from your passphrase,
  HKDF-SHA256 derives the recovery key, and every note is sealed with
  AES-256-GCM under its own random IV.
- **Markdown notes.** GitHub-flavoured Markdown with a themed preview for
  headings, lists, tables, code, links and task lists. A formatting bar and
  `Ctrl B` / `Ctrl I` / `Ctrl K` wrap the selection, and one press toggles
  headings, bullet and numbered lists, checklists, quotes and code blocks.
- **Encrypted attachments.** Attach images or files up to 10 MB. They are
  encrypted with the vault key before upload and inserted as ordinary Markdown
  links; images preview inline, and nothing decrypted is written to disk.
- **Bento board.** A wide window shows every note as a tinted tile. The tiles
  share one width, while their heights follow the note and stay inside a tight
  band; each tile drops into the shortest column, so the gaps between them stay
  even like a masonry wall. A right-click on a tile offers **Pin**,
  **Archive**, **Trash** and **Share link** without opening it; in the archive
  the same menu offers **Unarchive**, and in the trash it offers **Restore**
  and **Delete forever**. The trash view also has an **Empty trash** icon
  action that asks once before deleting everything in it.
- **Navigation rail and hashtags.** The wide window keeps **Notes**, **Archive**
  and **Trash**, the app menu right below them, and a **hashtag** list of every
  label used by a note in a left rail. Clicking a hashtag filters the board to it; the ☰ button
  folds the rail down to a strip of icons with no logo. **New note** is an
  icon-only plus at the top right, and the search field spans the board. In a
  phone-sized window the folded strip stays beside the list and is the only
  shelf switcher, and opening it floats the rail over the list until a tap
  outside folds it back.
- **Read by default.** Clicking a tile opens the note in a frame over the board,
  starting in the Markdown preview; the edit icon or `Ctrl E` switches to the
  source. Rendered text can be selected and copied with the mouse. The note's
  actions — back, pin, save, archive, trash, edit/preview, link and attach —
  are icon buttons with tooltips. The back chevron, `Esc` or a click on the
  dimmed board goes back.
- **Tiled and narrow windows.** Under 760 px the board becomes a list, and the
  list and the open note take turns filling the window: tap a note to read it,
  and the back icon goes back to the list. Nothing is clipped, however narrow
  the window gets.
- **Keyboard first.** Create, search, save, pin, archive, trash and switch
  views without leaving the keyboard.
- **A real sync model.** Changes are compared by version, three-way line
  merges keep edits from two devices, and overlapping lines open a dialog
  instead of silently losing work.
- **Offline work.** Editing, pinning, archiving and trashing keep working when
  the server can't be reached, and the draft stays on this device. Pressing
  **Save** checks the connection: a dropped link, a proxy or Cloudflare error
  (502/503/504, 520–525), or a revoked token opens the reconnect screen, and
  the note is saved as soon as the server answers. **Keep editing offline**
  returns to the note with the draft intact, and a rejected token gets its own
  field for a fresh one.
- **Labels and colours.** Notes carry comma-separated labels and one of eight
  colours, all encrypted with the note body.
- **Follows the desktop.** The whole palette comes from Omarchy's current
  `colors.toml`: background, surfaces, text, borders and accent, with the eight
  note colours drawn from its hues. Theme switches apply live, as do corner
  radius and the language selection, and the text is drawn in the system font
  picked under Omarchy's font setup.
- **Translations.** English, German, Spanish, French, Italian, Japanese,
  Brazilian Portuguese, Russian, Simplified Chinese and Arabic, including
  right-to-left layout.

![A note opened over the board, in the Markdown preview](docs/preview.png)

![The same note in edit mode, with icon actions and the formatting bar](docs/edit.png)

![The reconnect screen: the draft is kept and the passphrase reopens the server](docs/reconnect.png)

![Editing offline after dismissing the prompt, with the draft kept on the device](docs/offline.png)

![The context menu on a tile: pin, archive, trash and share link](docs/context.png)

![The trash view, with Empty trash above the notes](docs/trash.png)

![The note list alone in a narrow, tiled window](docs/compact.png)

![The rail opened over the list in a narrow window](docs/compact-nav.png)

![The note opened full-width in a narrow window, with the same icon actions](docs/compact-note.png)

![The folded navigation rail, with the board taking the full width](docs/collapsed.png)

## Install

On Arch or Omarchy:

```sh
git clone https://github.com/minhttx/noteflare-desktop
cd noteflare-desktop
bin/install
```

`bin/install` builds the working tree and installs it with `makepkg`, so the
app appears in the launcher. To build a package without installing:

```sh
cd pkgbuild
makepkg -f
```

The PKGBUILD is a development package: it builds the tree it sits in. Runtime
dependencies are `qt6-base`, `qt6-declarative`, `qt6-wayland`, `argon2`,
`openssl` and `hicolor-icon-theme`.

To run from the source tree without installing:

```sh
bin/build
./build/noteflare
```

## First run

1. Enter your NoteFlare server address, such as `https://notes.example.com`.
2. Paste an API token from **NoteFlare → Account → Integrations**.
3. Enter your vault passphrase. It is used locally to unwrap the vault key and
   is never written to disk.
4. If you have one, the recovery code can unlock the vault without the
   passphrase. Spaces, dashes and letter case are ignored; `O` reads as `0`
   and `I`/`L` as `1`.

The server address and API token are stored in
`~/.config/noteflare/config.json` with mode `0600`. The token is the only
credential persisted; the passphrase and the unwrapped vault key stay in
memory for the session. **Lock** forgets them until you unlock again.

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| `Ctrl N` | New note |
| `Ctrl S` | Save now |
| `Space` | Save when there are unsaved changes and you are not typing |
| `Ctrl E` | Toggle Markdown preview in the open note |
| `Ctrl F` | Search notes, closing the open note |
| `Ctrl R` | Sync now |
| `Ctrl 1` / `Ctrl 2` / `Ctrl 3` | Notes / archive / trash |
| `Ctrl P` | Pin or unpin |
| `Ctrl B` / `Ctrl I` | Bold or italic around the selection |
| `Ctrl K` | Insert a link |
| `Ctrl Shift A` | Archive or unarchive |
| `Ctrl Shift T` | Move to the trash or restore |
| `Ctrl Delete` | Delete forever (from the trash) |
| `Return` | Open the selected note |
| `Alt ↑` / `Alt ↓` | Previous or next note |
| `Q` | Quit, asking about unsaved changes |
| `?` | Show every shortcut |
| `Esc` | Close a dialog, the open note or the search |

## How encryption works

The server only ever stores ciphertext. On unlock the client:

1. normalises the passphrase to NFKC and runs Argon2id with the parameters the
   server supplied — after checking that memory is between 19 MiB and 4 GiB,
   iterations between 2 and 64, and parallelism between 1 and 16, so a hostile
   server cannot make guessing cheap;
2. unwraps the 32-byte data key with AES-256-GCM, using
   `noteflare:dek:v1` as associated data;
3. decrypts each note's JSON payload (`title`, `body`, `color`, `labels`) with
   AES-256-GCM, a fresh 12-byte random IV per write, and the note id as
   associated data, so ciphertext cannot be replayed onto another note.

Attachments use the same data key with the blob id as associated data
(`blob:<id>`). Their plaintext begins with a small header holding the MIME type
and, for non-images, the file name, so the server learns neither.

The recovery code takes a separate HKDF-SHA256 path to the same data key, which
is why a lost passphrase does not mean a lost vault.

Nothing is sent while the vault is locked. A write is only marked saved after
the server has accepted it; a failed save leaves the draft in place with the
error shown. If the server becomes unreachable or the session expires while a
note is being written, the draft is kept, the passphrase screen returns, and
the note is saved automatically once you re-authenticate.

## Shared links

**Share link** in a note's context menu seals a snapshot of the title and body
with a fresh random key and uploads only the ciphertext. The key lives in the
link's `#fragment`, which browsers never send, so a link looks like
`https://notes.example.com/s/<id>#<key>` and stops working after seven days.

Stock NoteFlare only lets its web app create links: API tokens are refused with
`403`. The app offers the link when the server allows one, and otherwise says
why and opens the web app, where **Share** does the same thing.

## Sync and conflicts

The app refreshes the full note list and compares versions instead of keeping
a server cursor, so a fresh install and a long-running client see the same
state. When a save fails because another device wrote first:

- non-overlapping line changes are merged with a three-way merge and saved
  automatically;
- edits that touch the same lines open a dialog offering **Keep mine**,
  **Keep server** or **Keep both**;
- a note deleted elsewhere is recreated from your copy rather than discarded.

## Development

```sh
bin/build     # qmake6 + make into build/
bin/test      # Qt Test suite (crypto, merge, API, Markdown, reconnect)
bin/install   # makepkg -fsi
```

The crypto uses `libargon2` and OpenSSL's `libcrypto`; the UI is plain QML with
no compiled component plugins, so the whole app is one binary plus its
resources.

Translation catalogs live in `src/i18n/*.json` and are flat maps from English
source text to the translated string. A counted string maps to CLDR plural
forms, for example:

```json
"%n note": { "one": "%n nota", "many": "%n notas", "other": "%n notas" }
```

## License

MIT. See [LICENSE](LICENSE).
