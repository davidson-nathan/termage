# Convenience targets for building, testing, and running Termage samples.
#
# Usage:
#   make c-sample-run     # build + run the C sample (default IMG/COLS)
#   make build           # refresh Go binding amalgamation + build C library
#   make test            # refresh Go binding amalgamation + run C tests
#   make help             # list all targets
#
# Overridable variables:
#   IMG  ?= samples/data/chicky_512.png   # image path (repo-root relative)
#   COLS ?= 40                            # render width in columns
#   TERMAGE_PROTOCOL                      # passed through from the environment

IMG  ?= samples/data/chicky_512.png
COLS ?= 40
GO   ?= go

.PHONY: build test lib ci c-sample-build c-sample-run c-gallery-build c-gallery-run c-gallery-matrix cpp-sample-build cpp-sample-run cpp-test-build cpp-test-run rust-sample-build rust-sample-run amalgamation-sync go-amalgamation-sync check-go-amalgamation go-version go-sample-update go-sample-build go-sample-run bundle release help

# Build the native library and refresh the checked-in Go binding snapshot.
build: go-amalgamation-sync
	cmake -B build
	cmake --build build -j

# Build and run the C unit suite from the current source and Go binding snapshot.
test: go-amalgamation-sync
	cmake -B build -DTERMAGE_BUILD_TESTS=ON
	cmake --build build -j
	ctest --test-dir build --output-on-failure

# Keep the existing library target as an alias for sample workflows.
lib: build

# Run the same single-platform checks as push CI. Release packaging is separate.
ci: amalgamation-sync
	pnpm --dir bindings/nodejs install --ignore-scripts
	pnpm --dir bindings/nodejs run format:check
	bash scripts/ci-check.sh native
	bash scripts/ci-check.sh python
	bash scripts/ci-check.sh node
	bash scripts/ci-check.sh contract

# Build the C showpng sample -> build/showpng_c
c-sample-build: lib
	cc -std=c17 -Wall -Iinclude samples/c/showpng.c build/libtermage.a -lm -o build/showpng_c

# Run the C sample: build/showpng_c $(IMG) $(COLS)
c-sample-run: c-sample-build
	build/showpng_c $(IMG) $(COLS)

# Build the C 4+2 gallery sample -> build/gallery_c
c-gallery-build: lib
	cc -std=c17 -Wall -Iinclude samples/c/gallery.c build/libtermage.a -lm -o build/gallery_c

# Run the C gallery with bundled sample photos. Omit both dimension variables
# to fit the terminal, or set both to size each tile canvas in cells.
GALLERY_COLS ?=
GALLERY_ROWS ?=

ifneq ($(filter c-gallery-run c-gallery-matrix,$(MAKECMDGOALS)),)
ifneq ($(strip $(GALLERY_COLS)),)
ifeq ($(strip $(GALLERY_ROWS)),)
$(error Set both GALLERY_COLS and GALLERY_ROWS, or leave both unset)
endif
else
ifneq ($(strip $(GALLERY_ROWS)),)
$(error Set both GALLERY_COLS and GALLERY_ROWS, or leave both unset)
endif
endif
GALLERY_DIMENSIONS := $(GALLERY_COLS) $(GALLERY_ROWS)
endif

c-gallery-run: c-gallery-build
	build/gallery_c \
		samples/data/building.jpg \
		samples/data/fruits.jpg \
		samples/data/chicky_512.png \
		samples/data/home.jpg \
		samples/data/butterfly.jpg \
		samples/data/gradient.png \
		$(GALLERY_DIMENSIONS)

# Run the gallery once for each cell-rendering strategy.
c-gallery-matrix: c-gallery-build
	@for strategy in blockfit dotcell halfblock; do \
		echo "gallery strategy: $$strategy"; \
		TERMAGE_PROTOCOL=$$strategy build/gallery_c \
			samples/data/building.jpg \
			samples/data/fruits.jpg \
			samples/data/chicky_512.png \
			samples/data/home.jpg \
			samples/data/butterfly.jpg \
			samples/data/gradient.png \
			$(GALLERY_DIMENSIONS) || exit $$?; \
	done

# Build the C++ showpng sample -> build/showpng_cpp
cpp-sample-build: lib
	g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude -Ibindings/cpp/include samples/cpp/showpng.cpp build/libtermage.a -lm -o build/showpng_cpp

# Run the C++ sample: build/showpng_cpp $(IMG) $(COLS)
cpp-sample-run: cpp-sample-build
	build/showpng_cpp $(IMG) $(COLS)

# Build the C++ binding API test suite -> build/termage_cpp_api
cpp-test-build: lib
	g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude -Ibindings/cpp/include \
		bindings/cpp/tests/api.cpp build/libtermage.a -lm -o build/termage_cpp_api

# Run the C++ binding tests (from repo root so fixture paths resolve)
cpp-test-run: cpp-test-build
	build/termage_cpp_api

# Build the Rust showpng example (workdir bindings/rust)
rust-sample-build: go-amalgamation-sync
	sh scripts/version.sh generate rust-module bindings/rust/termage-sys/src/version_generated.rs
	sh scripts/version.sh generate c-header include/termage_version_generated.h
	cd bindings/rust && cargo build -q -p termage --example showpng

# Run the Rust sample (workdir bindings/rust; IMG is repo-root relative -> ../../$(IMG))
rust-sample-run: rust-sample-build
	cd bindings/rust && cargo run -q -p termage --example showpng -- ../../$(IMG) $(COLS)

# Refresh all checked-in binding snapshots from the native sources.
amalgamation-sync:
	bash scripts/sync-amalgamation.sh

# Refresh only the generated Go binding amalgamation.
go-amalgamation-sync:
	bash scripts/sync-amalgamation.sh go

# CI freshness check: run before any automatic snapshot regeneration.
check-go-amalgamation:
	bash scripts/check-amalgamation.sh go

go-version:
	sh scripts/version.sh generate go-module bindings/go/version_generated.go
	sh scripts/version.sh generate c-header bindings/go/internal/native/termage_version_generated.h

# Build the Go showpng sample -> build/showpng_go (workdir samples/go/showpng)
# Refresh the published binding and record its version in the sample's go.mod.
go-sample-update:
	cd samples/go/showpng && GOWORK=off $(GO) get github.com/davidson-nathan/termage/bindings/go@latest

# The published binding includes its C amalgamation.
go-sample-build: go-amalgamation-sync go-sample-update
	mkdir -p build
	cd samples/go/showpng && env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false $(GO) build -mod=mod -o ../../../build/showpng_go .

# Run the Go sample: build/showpng_go $(IMG) $(COLS)
go-sample-run: go-sample-build
	env -u LD_LIBRARY_PATH build/showpng_go $(IMG) $(COLS)

# Generate the drop-in C, C++, and Rust bundle under dist/bundle.
bundle: amalgamation-sync
	python3 tools/make_release_bundle.py

# Build the complete local release archive set under dist/release.
release: amalgamation-sync
	TERMAGE_SIGN=0 bash scripts/make-release.sh

# List all targets
help:
	@echo "Targets:"
	@echo "  ci           - run the push CI checks on the current platform"
	@echo "  build        - refresh Go bindings and build the C library"
	@echo "  test         - refresh Go bindings, build, and run C tests"
	@echo "  check-go-amalgamation - fail if the committed Go snapshot is stale"
	@echo "  lib          - alias for build"
	@echo "  c-sample-build - build the C showpng sample -> build/showpng_c"
	@echo "  c-sample-run   - run the C sample: build/showpng_c \$$(IMG) \$$(COLS)"
	@echo "  c-gallery-build - build the C 4+2 gallery sample -> build/gallery_c"
	@echo "  c-gallery-run   - run the 4+2 gallery with bundled photos"
	@echo "  c-gallery-matrix - run the gallery with BlockFit, Dot-cell, and half-block"
	@echo "                     set both GALLERY_COLS and GALLERY_ROWS or neither"
	@echo "  cpp-sample-build - build the C++ showpng sample -> build/showpng_cpp"
	@echo "  cpp-sample-run   - run the C++ sample: build/showpng_cpp \$$(IMG) \$$(COLS)"
	@echo "  cpp-test-build - build the C++ binding API tests -> build/termage_cpp_api"
	@echo "  cpp-test-run   - run the C++ binding tests (repo-root fixtures)"
	@echo "  rust-sample-build - build the Rust showpng example (cargo, workdir bindings/rust)"
	@echo "  rust-sample-run   - run the Rust sample: cargo run --example showpng -- ../../\$$(IMG) \$$(COLS)"
	@echo "  go-amalgamation-sync - refresh the generated Go binding amalgamation"
	@echo "  amalgamation-sync - refresh Go, Python and Node.js binding snapshots"
	@echo "  go-sample-build - build the Go showpng sample -> build/showpng_go"
	@echo "  go-sample-run   - run the Go sample: build/showpng_go \$$(IMG) \$$(COLS)"
	@echo "  bundle          - generate the C, C++, and Rust bundle folder dist/bundle"
	@echo "  release         - build all local release archives under dist/release"
	@echo "  help         - list all targets"
	@echo "Variables: IMG (default: $(IMG)), COLS (default: $(COLS)), GALLERY_COLS and GALLERY_ROWS (set together), TERMAGE_PROTOCOL (env)"

.PHONY: version-test
version-test: go-amalgamation-sync ## Test release version verification
	python3 -B scripts/test-release-artifacts.py
	sh scripts/test-version.sh

# Verify the artifacts produced by the existing release workflow.
.PHONY: version-e2e
version-e2e: version-test ## Verify version propagation through builds
	python3 -B scripts/test-version-build.py
	@if [ -n "$(RELEASE_TAG)$(ARTIFACT_DIR)" ]; then \
		test -n "$(RELEASE_TAG)" && test -n "$(ARTIFACT_DIR)" || { echo "Provide both RELEASE_TAG and ARTIFACT_DIR"; exit 2; }; \
		python3 -B scripts/check-release-artifacts.py termage "$(RELEASE_TAG)" "$(ARTIFACT_DIR)"; \
	fi
