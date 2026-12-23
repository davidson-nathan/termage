# Generated native implementation

The Go module compiles `termage.c` and `termage.h` through cgo by default.
These files are generated from the repository sources and vendored codecs by
`tools/amalgamate.py`.

## Refresh the snapshot

From the repository root, run

```sh
bash scripts/sync-amalgamation.sh go
```

## Verify the snapshot

```sh
bash scripts/check-amalgamation.sh go
```

The check compares generated files and version metadata. Commit the refreshed
snapshot with the source changes that produced it.

The module's [third-party notices](../../THIRD_PARTY_LICENSES.txt) cover the
bundled miniz, stb_image, and libwebp code. See the [Go binding guide](../../README.md)
for consumer setup.
