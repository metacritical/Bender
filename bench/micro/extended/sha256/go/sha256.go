// AI-authored (agent-generated) Go translation of the sha256 benchmark workload (see sha256/c/sha256_main.c)
// with an explicit SHA-256 (FIPS 180-4) implementation (no crypto/sha256).  Written for this suite; no
// third-party source copied.  Workload: for ROUNDS rounds, for each line of data.txt, append hex(sha256(line))
// to allHash; print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).  Usage: app ROUNDS
package main

import (
	"bytes"
	"fmt"
	"math/bits"
	"os"
	"strconv"
)

var k = [64]uint32{
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
}

func compress(h *[8]uint32, blk []byte) {
	var w [64]uint32
	for i := 0; i < 16; i++ {
		w[i] = uint32(blk[4*i])<<24 | uint32(blk[4*i+1])<<16 | uint32(blk[4*i+2])<<8 | uint32(blk[4*i+3])
	}
	for i := 16; i < 64; i++ {
		s0 := bits.RotateLeft32(w[i-15], -7) ^ bits.RotateLeft32(w[i-15], -18) ^ (w[i-15] >> 3)
		s1 := bits.RotateLeft32(w[i-2], -17) ^ bits.RotateLeft32(w[i-2], -19) ^ (w[i-2] >> 10)
		w[i] = w[i-16] + s0 + w[i-7] + s1
	}
	a, b, c, d, e, f, g, hh := h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7]
	for i := 0; i < 64; i++ {
		s1 := bits.RotateLeft32(e, -6) ^ bits.RotateLeft32(e, -11) ^ bits.RotateLeft32(e, -25)
		ch := (e & f) ^ (^e & g)
		t1 := hh + s1 + ch + k[i] + w[i]
		s0 := bits.RotateLeft32(a, -2) ^ bits.RotateLeft32(a, -13) ^ bits.RotateLeft32(a, -22)
		maj := (a & b) ^ (a & c) ^ (b & c)
		t2 := s0 + maj
		hh, g, f, e, d, c, b, a = g, f, e, d+t1, c, b, a, t1+t2
	}
	h[0] += a
	h[1] += b
	h[2] += c
	h[3] += d
	h[4] += e
	h[5] += f
	h[6] += g
	h[7] += hh
}

func sha256(msg []byte) [8]uint32 {
	h := [8]uint32{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}
	n := len(msg) / 64 * 64
	for i := 0; i < n; i += 64 {
		compress(&h, msg[i:i+64])
	}
	var tail [128]byte
	rem := copy(tail[:], msg[n:])
	tail[rem] = 0x80
	total := 64
	if rem >= 56 {
		total = 128
	}
	bl := uint64(len(msg)) * 8
	for i := 0; i < 8; i++ {
		tail[total-1-i] = byte(bl >> (8 * uint(i)))
	}
	for i := 0; i < total; i += 64 {
		compress(&h, tail[i:i+64])
	}
	return h
}

func appendHex(dst []byte, h [8]uint32) []byte {
	return append(dst, fmt.Sprintf("%08x%08x%08x%08x%08x%08x%08x%08x", h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7])...)
}

func main() {
	rounds := 2
	if len(os.Args) > 1 {
		rounds, _ = strconv.Atoi(os.Args[1])
	}
	text, err := os.ReadFile("data.txt")
	if err != nil {
		panic(err)
	}
	var lines [][]byte
	for _, l := range bytes.Split(text, []byte("\n")) {
		if len(l) > 0 {
			lines = append(lines, l)
		}
	}
	all := make([]byte, 0, rounds*len(lines)*64)
	for r := 0; r < rounds; r++ {
		for _, l := range lines {
			all = appendHex(all, sha256(l))
		}
	}
	fmt.Println(string(appendHex(nil, sha256(bytes.Join(lines, nil)))))
	fmt.Println(string(appendHex(nil, sha256(all))))
}
