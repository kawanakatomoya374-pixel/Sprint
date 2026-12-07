// A TLS server on Go's crypto/tls for the SprintSSL interop tests (an implementation independent of OpenSSL and BearSSL).
// usage: goserver -port 14434 -cert chain.pem -key key.pem [-min 1.2] [-max 1.3] [-curves X25519,P256] [-suites NAME,NAME] [-clientca ca.pem] [-alpn http/1.1]
//go:debug tlsmlkem=1
package main

import (
	"crypto/tls"
	"crypto/x509"
	"flag"
	"fmt"
	"net"
	"os"
	"strings"
)

var versions = map[string]uint16{"1.0": tls.VersionTLS10, "1.1": tls.VersionTLS11, "1.2": tls.VersionTLS12, "1.3": tls.VersionTLS13}
var curves = map[string]tls.CurveID{"X25519": tls.X25519, "P256": tls.CurveP256, "P384": tls.CurveP384, "X25519MLKEM768": tls.X25519MLKEM768}

func main() {
	port := flag.String("port", "14434", "")
	cert := flag.String("cert", "", "")
	key := flag.String("key", "", "")
	min := flag.String("min", "1.2", "")
	max := flag.String("max", "1.3", "")
	cv := flag.String("curves", "", "")
	suites := flag.String("suites", "", "")
	clientca := flag.String("clientca", "", "")
	alpn := flag.String("alpn", "", "")
	echcfg := flag.String("echconfig", "", "ECHConfig file")
	echkey := flag.String("echkey", "", "ECH private key file")
	flag.Parse()
	kp, err := tls.LoadX509KeyPair(*cert, *key)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	cfg := &tls.Config{Certificates: []tls.Certificate{kp}, MinVersion: versions[*min], MaxVersion: versions[*max]}
	if *cv != "" {
		for _, c := range strings.Split(*cv, ",") {
			cfg.CurvePreferences = append(cfg.CurvePreferences, curves[c])
		}
	}
	if *suites != "" {
		for _, n := range strings.Split(*suites, ",") {
			for _, s := range tls.CipherSuites() {
				if s.Name == n {
					cfg.CipherSuites = append(cfg.CipherSuites, s.ID)
				}
			}
		}
	}
	if *clientca != "" {
		pem, _ := os.ReadFile(*clientca)
		pool := x509.NewCertPool()
		pool.AppendCertsFromPEM(pem)
		cfg.ClientCAs = pool
		cfg.ClientAuth = tls.RequireAndVerifyClientCert
	}
	if *alpn != "" {
		cfg.NextProtos = []string{*alpn}
	}
	if *echcfg != "" {
		c, _ := os.ReadFile(*echcfg)
		k, _ := os.ReadFile(*echkey)
		cfg.EncryptedClientHelloKeys = []tls.EncryptedClientHelloKey{{Config: c, PrivateKey: k, SendAsRetry: true}}
	}
	ln, err := net.Listen("tcp", "127.0.0.1:"+*port)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	fmt.Println("ready")
	for {
		c, err := ln.Accept()
		if err != nil {
			return
		}
		go func(c net.Conn) {
			defer c.Close()
			t := tls.Server(c, cfg)
			if err := t.Handshake(); err != nil {
				fmt.Fprintln(os.Stderr, "handshake:", err)
				return
			}
			buf := make([]byte, 4096)
			for {
				n, err := t.Read(buf)
				if n > 0 && strings.Contains(string(buf[:n]), "\r\n\r\n") {
					st := t.ConnectionState()
					body := "hello from go " + tls.VersionName(st.Version)
					t.Write([]byte(fmt.Sprintf("HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n%s", len(body), body)))
				}
				if err != nil {
					return
				}
			}
		}(c)
	}
}
