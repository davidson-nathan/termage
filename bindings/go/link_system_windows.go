// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build windows && termage_system

package termage

/*
#cgo LDFLAGS: -ltermage
#cgo CFLAGS: -std=c17
*/
import "C"

const vendoredLibrary = false
