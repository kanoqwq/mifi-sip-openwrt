package gateway

import (
	"crypto/rand"
	"encoding/hex"
	"fmt"
	"net"
	"strings"
	"sync"
	"time"
)

func randomID() string {
	var b [12]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic("kernel randomness unavailable")
	}
	return hex.EncodeToString(b[:])
}
func addressURI(header string) string {
	header = strings.TrimSpace(header)
	if i := strings.Index(header, "<"); i >= 0 {
		if j := strings.Index(header[i+1:], ">"); j >= 0 {
			return header[i+1 : i+1+j]
		}
	}
	return strings.Split(header, ";")[0]
}
func viaBranch(via string) string {
	for _, p := range strings.Split(via, ";")[1:] {
		v := strings.SplitN(strings.TrimSpace(p), "=", 2)
		if len(v) == 2 && strings.EqualFold(v[0], "branch") {
			return v[1]
		}
	}
	return ""
}
func (s *Server) via(transport, branch string) string {
	return fmt.Sprintf("SIP/2.0/%s %s;branch=z9hG4bK-%s;rport", strings.ToUpper(transport), s.Config.Listen, branch)
}
func (s *Server) emit(raw []byte, endpoint, transport string) {
	if s.Send != nil {
		s.Send(raw, endpoint, transport)
		return
	}
	s.mu.Lock()
	udp := s.udp
	var conn net.Conn
	if transport == "tcp" {
		for c := range s.connections {
			if c.RemoteAddr().String() == endpoint {
				conn = c
				break
			}
		}
	}
	s.mu.Unlock()
	if transport == "udp" && udp != nil {
		if addr, e := net.ResolveUDPAddr("udp4", endpoint); e == nil {
			udp.WriteToUDP(raw, addr)
		}
	}
	if conn != nil {
		value, ok := s.tcpWrites.Load(conn)
		if !ok {
			return
		}
		lock := value.(*sync.Mutex)
		lock.Lock()
		defer lock.Unlock()
		conn.SetWriteDeadline(time.Now().Add(5 * time.Second))
		for len(raw) > 0 {
			n, e := conn.Write(raw)
			if e != nil || n == 0 {
				return
			}
			raw = raw[n:]
		}
	}
}
