# Owner pages

A test build or a set of decisions goes to the owner as one page: what to
install and prepare (each command with a Copy button), pictures, things to
try (each marked Works / Problem / Not tried, with a note), and questions
with options and one recommendation each.

The page is **one self-contained HTML file** (pictures inside) that the
owner opens from the disk. No account and no server is involved, so it
works whichever Claude account a session uses, and also in a sandboxed
browser (Firefox as a Flatpak only receives the one file).

## Making a page

1. Write the spec `dev/pages/<id>.json`, for example
   `dev/pages/p25a-dev2.json`:
   - `id`, `title`, `summaryTitle`, `eyebrow`, `heading`, `lead` (HTML);
   - `facts`: `[value, label]` pairs; the value `"auto"` counts the checks;
   - `setup.items`: `heading`, `cmd` (gets a Copy button), `hint` (HTML);
   - `images.items`: `src` (a screenshot, relative to the repository),
     optional `crop` and `resize` (ImageMagick geometry), `alt`, `caption`;
   - `checks`: `{"sub": "group name"}` rows and
     `{"id", "what", "how", "cmd"?, "img"?}` items. With `img` (`src`,
     optional `crop`, `resize`, `alt`) the check shows that picture and is
     marked **Accept / Reject / Skip**: what Claude tested itself, for the
     owner to accept or reject from the picture (D-060). Without it: Works /
     Problem / Not tried, for what only the owner can try;
   - `questions`: `{"group", "id", "title", "ctx", "options": [{"v",
     "label", "det", "rec"?}]}`; the recommended option is preselected.
     With `"ask": true` it is not: for an answer that is an OK to push,
     publish or delete, the owner ticks it themselves.
     With `"row": true` a question is one short row for long lists of
     decisions: `ctx` (what happens), `fix` (what changes), `items` (a list
     that opens on a click) and the options in one line, without `det`;
   - `groupNotes`: `{"group name": "one sentence under its heading"}`.
   A page may have only questions, without `checks`.
2. Make the page and test it:

   ```
   dev/scripts/owner-page.py dev/pages/<id>.json
   xvfb-run -a dev/scripts/owner-page-test.py build/owner-pages/<id>.html [shot.png]
   ```

3. Give the owner the command it prints:
   `xdg-open ~/Projects/panero/build/owner-pages/<id>.html`.

Commit the spec with the records; the page itself is a build output.

## The answers

- They stay in the owner's browser while the page is open or reopened.
- **Save results** writes `<id>-results.json` (normally to `~/Downloads`):
  the answers, and the same readable summary as **Copy summary**. The next
  session reads that file; with the spec it has the full questions.
- **Load results…** fills the page from such a file (another browser,
  another computer).
- **Copy summary** gives the same text to paste into the chat.

The template also runs as a claude.ai page: there it saves to the page's
database document `tests/<id>` and shows **Submit** instead of
**Save results**.

The template is `dev/pages/template.html`; change its look or behaviour
there, then run `owner-page-test.py`.
