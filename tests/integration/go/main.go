package main

import "github.com/davidson-nathan/termage/bindings/go"

func main() {
	if termage.Version() == "" {
		panic("termage binding version stamp mismatch")
	}
}
