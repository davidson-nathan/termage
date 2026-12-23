# Codec parity tests

`test_parity` produces a deterministic snapshot of the JPEG and WebP fixture
corpus, including all three frames of `webp/animated.webp`. The vendor and
system builds must agree on dimensions, RGBA plane shape, stride, and alpha.

JPEG decoding can differ in low-order bits across implementations. The
comparator permits a maximum absolute channel difference of **8** and a
per-record mean absolute difference of **1.0**. Review any proposed threshold
change as a compatibility contract change.

## Compare vendor and system builds

From the repository root, with system JPEG and WebP development packages and
pkg-config installed, run

```sh
cmake -S . -B build/parity-vendor -DTERMAGE_JPEG=vendor -DTERMAGE_WEBP=vendor
cmake --build build/parity-vendor --target test_parity
build/parity-vendor/tests/parity/test_parity --output /tmp/termage-vendor.parity

cmake -S . -B build/parity-system -DTERMAGE_JPEG=system -DTERMAGE_WEBP=system
cmake --build build/parity-system --target test_parity
build/parity-system/tests/parity/test_parity --output /tmp/termage-system.parity

python3 tests/parity/compare_parity.py \
  /tmp/termage-vendor.parity /tmp/termage-system.parity
```

CI runs the comparison and the unit test for each configuration. The unit
test also checks that the corpus is present and decodable.
