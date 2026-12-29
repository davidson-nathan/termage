// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build (unix || windows) && !termage_system

package termage

/*
#cgo CFLAGS: -std=c17 -I${SRCDIR}/internal/native -Wno-pragmas
#cgo !linux,!darwin,!windows CFLAGS: -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700
#cgo !windows LDFLAGS: -lm
#include "internal/native/termage.c"
*/
import "C"

const vendoredLibrary = true
