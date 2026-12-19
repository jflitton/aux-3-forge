# Running a pkg server

A server is a directory of files on any web server that answers plain HTTP: the
packages, `index` listing them and `index.sig` signing it ([formats.md](formats.md)).
The tools are in `tools/` at the top of the repository, and the commands here run there.

## Once: the signing key

    tools/pkg-repo.py keygen ~/pkg.key

writes the secret key to `~/pkg.key` (readable only by you) and prints the public
key. Keep the secret one private and backed up: anyone who has it can sign package lists
pkg will trust, and without it you can't sign new ones. Never commit it. `pkg-repo.py`
also takes a `.env` file holding the key as `PKG_KEY=ed25519-secret ...` wherever it
takes a key file; `.env` at the top of the repository is ignored by git.

The public key is what pkg trusts. For the default server, put it in
`default_keys` in `src/defaults.h`, with the server's address in `DEFAULT_SERVER`, and
release a new pkg. Any other server's users add it to `/etc/pkg.conf` beside the default
one (`main`), under a name they choose:

    repo NAME http://example.com/aux/ PUBLIC-KEY

and install its packages as `NAME/PACKAGE`, or by the package's name alone if main
hasn't one by that name. A server meant to replace main, such as a fork of it, is a
`server` line and a `key` line instead.

To change keys, either add the new public key to `default_keys` beside the old and
release pkg, then once that's in use sign with the new key and drop the old one; or give
`default_keys` only the new key and sign lists with both until pkgs that trust only the
old one don't matter: put the new key in `.env` as `PKG_KEY` and the old one as
`PKG_OLD_KEY`, and `pkg-repo.py` and `pkg-publish.py` sign with both. For another server,
its users add the new key to its repo line beside the old.

## Each time you publish

1. Build each package into the server's directory: `tools/pkg-build.py SRC site/packages`.
   Keep the newest version of every package already published there too: a package that
   isn't there leaves the list.
2. List and sign them: `tools/pkg-repo.py index site KEYFILE`. This writes
   `site/index` and `site/index.sig`, listing the newest version of each `*.pkg` under
   `site` and dated now. pkg refuses a list dated earlier than the one it has, so each
   list must be dated later than the last (`-d SECONDS` sets the date, if this machine's
   clock can't be trusted to).
3. Upload the packages first, then `index` and `index.sig`, so the list never names a
   package that isn't there yet.

For a server whose files are in an S3 bucket, `tools/publish.sh site s3://BUCKET
http://SERVER/` does step 3. It uploads the new packages, checks each comes back from
the server as sent, then uploads `index.sig` and `index`, with the caching below. It
refuses to replace a package that's up already with a different file: a new build needs
a new version. If it can't tell whether a package is up already (the AWS CLI's sign-in
has expired, say), it stops before uploading anything. To try a list out first, publish
it to a directory of its own (`s3://BUCKET/test http://SERVER/test/`) and `pkg update -s
http://SERVER/test/`.

Once a server in S3 is up, `tools/pkg-publish.py KEYFILE s3://BUCKET http://SERVER/
PACKAGE...` does all three: it downloads every package the server's list names into
`build/site/`, checking the list's signature and each package against it, adds
`PACKAGE...` under `packages/`, signs the new list, dated later than the old one, and
runs `publish.sh`. A new version takes its package's line in the list; the older package
stays on the server, unlisted, so a pkg that read the old list can still fetch it. It
refuses a package older than the one listed. With `-n` it stops before uploading. pkg's
`make release` and the ports publish with it.

## What a server needs

- **Answer plain HTTP, and don't redirect it to HTTPS.** pkg can't use HTTPS, and refuses
  a redirect to it. Browsers can still be given HTTPS.
- **Don't cache `index` and `index.sig`, or only briefly.** They change with every
  publish, and pkg reads them as a pair: a cached copy of one beside a new copy of the
  other looks unsigned until both are new.
- **Packages can be cached for as long as you like.** Once published, a package never
  changes: a new version is a new file.
- **A missing file is a 404**, not a 403 (as a private S3 bucket gives when its reader
  may not list it): pkg takes a 404 for `index.sig` to mean the list isn't signed, and
  anything else as an error.
- pkg sends `Host`, asks for no compression and accepts chunked replies, so any HTTP/1.1
  server works.

## Mirrors

A mirror is a copy of every file, at the same paths, updated with `index` and
`index.sig` together as above. It needs no key of its own: the lists are signed and name
packages relative to the server. Main's users point a `server` line at a mirror of it;
another server's users change the URL on its repo line.

## Trying it locally

    python3 -m http.server -d site 8000

and on the Mac (or `build/host/pkg -r SOMEDIR` on this one), with the key in
`/etc/pkg.conf`: `pkg update -s http://YOUR-MAC:8000/`.
