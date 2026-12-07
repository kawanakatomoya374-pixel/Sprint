//go:debug tlsmlkem=1
// HTTP/2 peer for the SprintSSL tests (Go's net/http): "goh2 client -addr host:port -ca root.pem [-sni name]" or "goh2 server -port N -cert c.pem -key k.pem"
package main

import (
	"bytes"
	"crypto/tls"
	"crypto/x509"
	"fmt"
	"io"
	"net/http"
	"os"
	"sync"
)

func pattern(n int, mul int) []byte {
	b := make([]byte, n)
	for i := range b {
		b[i] = byte(i * mul)
	}
	return b
}

func main() {
	args := map[string]string{"-sni": "interop.test", "-port": "14435"}
	for i := 2; i+1 < len(os.Args); i += 2 {
		args[os.Args[i]] = os.Args[i+1]
	}
	if os.Args[1] == "server" {
		mux := http.NewServeMux()
		mux.HandleFunc("/hello", func(w http.ResponseWriter, r *http.Request) { fmt.Fprintf(w, "hello from go %s", r.Proto) })
		mux.HandleFunc("/echo", func(w http.ResponseWriter, r *http.Request) { io.Copy(w, r.Body) })
		mux.HandleFunc("/big", func(w http.ResponseWriter, r *http.Request) { w.Write(pattern(300000, 1)) })
		mux.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) { fmt.Fprintf(w, "ok %s %s", r.Proto, r.URL.Path) })
		err := http.ListenAndServeTLS("127.0.0.1:"+args["-port"], args["-cert"], args["-key"], mux)
		fmt.Println(err)
		return
	}
	pool := x509.NewCertPool()
	pem, _ := os.ReadFile(args["-ca"])
	pool.AppendCertsFromPEM(pem)
	tr := &http.Transport{TLSClientConfig: &tls.Config{RootCAs: pool, ServerName: args["-sni"]}, ForceAttemptHTTP2: true}
	c := &http.Client{Transport: tr}
	base := "https://" + args["-addr"]
	fail := func(m string) { fmt.Println("RESULT error", m); os.Exit(1) }
	r, err := c.Get(base + "/hello")
	if err != nil {
		fail(err.Error())
	}
	b, _ := io.ReadAll(r.Body)
	if r.ProtoMajor != 2 || !bytes.Contains(b, []byte("hello")) {
		fail(fmt.Sprintf("GET: %s %q", r.Proto, b))
	}
	up := pattern(200000, 3)
	r, err = c.Post(base+"/echo", "application/octet-stream", bytes.NewReader(up))
	if err != nil {
		fail(err.Error())
	}
	b, _ = io.ReadAll(r.Body)
	if !bytes.Equal(b, up) {
		fail(fmt.Sprintf("echo differs (%d bytes)", len(b)))
	}
	r, err = c.Get(base + "/big")
	if err != nil {
		fail(err.Error())
	}
	b, _ = io.ReadAll(r.Body)
	if !bytes.Equal(b, pattern(300000, 1)) {
		fail("big differs")
	}
	var wg sync.WaitGroup
	errs := make(chan string, 8)
	for i := 0; i < 8; i++ {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			rr, err := c.Get(fmt.Sprintf("%s/p%d", base, i))
			if err != nil {
				errs <- err.Error()
				return
			}
			bb, _ := io.ReadAll(rr.Body)
			if !bytes.Contains(bb, []byte(fmt.Sprintf("/p%d", i))) {
				errs <- "concurrent mismatch"
			}
		}(i)
	}
	wg.Wait()
	select {
	case e := <-errs:
		fail(e)
	default:
	}
	fmt.Println("RESULT ok 200 proto=HTTP/2.0")
}
