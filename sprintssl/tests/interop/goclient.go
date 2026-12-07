// A TLS client built on Go's crypto/tls, for interop_server.py: it connects to a Sprint server, sends a request and prints what was negotiated.
// build: GO111MODULE=off go build -o goclient interop/goclient.go
//go:debug tlsmlkem=1
package main

import (
	"crypto/tls"
	"crypto/x509"
	"flag"
	"fmt"
	"io"
	"os"
	"strings"
)

func main() {
	addr := flag.String("addr", "127.0.0.1:4433", "")
	sni := flag.String("sni", "interop.test", "")
	ca := flag.String("ca", "", "")
	min := flag.String("min", "1.2", "")
	max := flag.String("max", "1.3", "")
	curves := flag.String("curves", "", "comma list: X25519,P256,P384")
	suites := flag.String("suites", "", "comma list of TLS 1.2 suite names")
	cert := flag.String("cert", "", "")
	key := flag.String("key", "", "")
	alpn := flag.String("alpn", "", "")
	n := flag.Int("n", 1, "connections (the second resumes the first)")
	echlist := flag.String("echlist", "", "ECHConfigList file")
	flag.Parse()
	ver := map[string]uint16{"1.0": tls.VersionTLS10, "1.1": tls.VersionTLS11, "1.2": tls.VersionTLS12, "1.3": tls.VersionTLS13}
	pool := x509.NewCertPool()
	pem, err := os.ReadFile(*ca)
	if err != nil || !pool.AppendCertsFromPEM(pem) {
		fmt.Println("RESULT error cannot load the CA")
		os.Exit(2)
	}
	cfg := &tls.Config{RootCAs: pool, ServerName: *sni, MinVersion: ver[*min], MaxVersion: ver[*max], ClientSessionCache: tls.NewLRUClientSessionCache(4)}
	if *curves != "" {
		m := map[string]tls.CurveID{"X25519": tls.X25519, "P256": tls.CurveP256, "P384": tls.CurveP384, "X25519MLKEM768": tls.X25519MLKEM768}
		for _, c := range strings.Split(*curves, ",") {
			cfg.CurvePreferences = append(cfg.CurvePreferences, m[c])
		}
	}
	if *suites != "" {
		for _, c := range strings.Split(*suites, ",") {
			for _, s := range tls.CipherSuites() {
				if s.Name == c {
					cfg.CipherSuites = append(cfg.CipherSuites, s.ID)
				}
			}
		}
	}
	if *alpn != "" {
		cfg.NextProtos = strings.Split(*alpn, ",")
	}
	if *cert != "" {
		c, err := tls.LoadX509KeyPair(*cert, *key)
		if err != nil {
			fmt.Println("RESULT error", err)
			os.Exit(2)
		}
		cfg.Certificates = []tls.Certificate{c}
	}
	if *echlist != "" {
		l, _ := os.ReadFile(*echlist)
		cfg.EncryptedClientHelloConfigList = l
	}
	rc := 0
	for i := 0; i < *n; i++ {
		conn, err := tls.Dial("tcp", *addr, cfg)
		if err != nil {
			fmt.Println("RESULT error", err)
			rc = 1
			continue
		}
		fmt.Fprintf(conn, "GET / HTTP/1.0\r\n\r\n")
		body, _ := io.ReadAll(conn)
		st := conn.ConnectionState()
		fmt.Printf("RESULT ok version=%x suite=%s resumed=%v alpn=%s body=%q\n", st.Version, tls.CipherSuiteName(st.CipherSuite), st.DidResume, st.NegotiatedProtocol, string(body))
		if *echlist != "" {
			fmt.Printf("ECH accepted=%v\n", st.ECHAccepted)
		}
		conn.Close()
	}
	os.Exit(rc)
}
