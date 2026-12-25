# Generated native implementation

The default Go build uses cgo to compile the bundled C library. Edit the
original sources or vendored codecs, then regenerate `termage.c` and
`termage.h` with the commands below.

## Refresh the snapshot

Run both commands from the repository root.

```sh
bash scripts/sync-amalgamation.sh go
bash scripts/check-amalgamation.sh go
```

The check compares generated files and version metadata. Commit the refreshed
snapshot with the source changes that produced it.

The module's [third-party notices](https://github.com/davidson-nathan/termage/blob/main/bindings/go/THIRD_PARTY_LICENSES.txt) cover the
bundled miniz, stb_image, and libwebp code. See the [Go binding guide](https://github.com/davidson-nathan/termage/blob/main/bindings/go/README.md)
for consumer setup.
