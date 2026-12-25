package main

import (
	"errors"
	"fmt"
	"io"
	"net"
	"testing"

	"doubletake/airplay"
)

func TestExplainNamesWhatTheReceiverDid(t *testing.T) {
	refused := &net.OpError{Op: "dial", Err: errors.New("connection refused")}
	for _, test := range []struct {
		action string
		err    error
		want   string
	}{
		{"connect", fmt.Errorf("pair-pin-start: %w", &airplay.HTTPStatusError{StatusCode: 403}), "It refused the connection. Check who can use AirPlay in its settings."},
		{"connect", fmt.Errorf("read response header: %w", io.EOF), "It stopped answering."},
		{"wait", refused, "It stopped answering."},
		{"code", errors.New("M4 error 2"), "It didn't accept the code or password."},
		{"connect", errors.New("no video stream"), "VNDegen couldn't start the stream."},
	} {
		if got := explain(test.action, test.err); got != test.want {
			t.Errorf("%s %v: got %q", test.action, test.err, got)
		}
	}
}
