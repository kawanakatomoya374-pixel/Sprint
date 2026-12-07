// ML-KEM-768 reference for mlkem_test.py (Go's crypto/mlkem): "ek <hex seed>", "encaps <hex ek>", "decaps <hex seed> <hex ct>"
package main

import (
	"crypto/mlkem"
	"encoding/hex"
	"fmt"
	"os"
)

func must[T any](v T, err error) T {
	if err != nil {
		fmt.Println("error:", err)
		os.Exit(1)
	}
	return v
}

func main() {
	switch os.Args[1] {
	case "ek":
		dk := must(mlkem.NewDecapsulationKey768(must(hex.DecodeString(os.Args[2]))))
		fmt.Println(hex.EncodeToString(dk.EncapsulationKey().Bytes()))
	case "encaps":
		ek := must(mlkem.NewEncapsulationKey768(must(hex.DecodeString(os.Args[2]))))
		ss, ct := ek.Encapsulate()
		fmt.Println(hex.EncodeToString(ct))
		fmt.Println(hex.EncodeToString(ss))
	case "decaps":
		dk := must(mlkem.NewDecapsulationKey768(must(hex.DecodeString(os.Args[2]))))
		fmt.Println(hex.EncodeToString(must(dk.Decapsulate(must(hex.DecodeString(os.Args[3]))))))
	}
}
