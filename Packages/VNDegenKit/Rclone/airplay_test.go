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

func TestAsksForACodeWhenAReceiverRejectsAnOpenStream(t *testing.T) {
	receiver, err := airplay.NewReceiverServer(airplay.ReceiverConfig{ListenAddress: "127.0.0.1:0", Profile: airplay.ReceiverProfileLG})
	if err != nil {
		t.Fatal(err)
	}
	go receiver.Serve(t.Context())
	defer receiver.Close()
	session := newAirPlaySession(airPlayRequest{Action: "connect", Host: "127.0.0.1", Port: receiver.Addr().(*net.TCPAddr).Port, LeadMillis: 75})
	defer session.cancel()
	if reply := session.run(session.request); reply.State != "code" {
		t.Fatalf("got %+v", reply)
	}
}

func TestPairsWithEveryKindOfReceiver(t *testing.T) {
	const code = "4321"
	for _, test := range []struct {
		profile airplay.ReceiverProfile
		auth    airplay.ReceiverAuthMode
		asks    string
	}{
		{airplay.ReceiverProfileModern, airplay.ReceiverAuthNone, "ready"},
		{airplay.ReceiverProfileModern, airplay.ReceiverAuthPIN, "code"},
		{airplay.ReceiverProfileModern, airplay.ReceiverAuthPassword, "password"},
		{airplay.ReceiverProfileModern, airplay.ReceiverAuthDigest, "password"},
		{airplay.ReceiverProfileRoku, airplay.ReceiverAuthNone, "ready"},
		{airplay.ReceiverProfileLG, airplay.ReceiverAuthNone, "ready"},
		{airplay.ReceiverProfileLG, airplay.ReceiverAuthPIN, "code"},
		{airplay.ReceiverProfileAppleTV3, airplay.ReceiverAuthNone, "ready"},
		{airplay.ReceiverProfileAppleTV3, airplay.ReceiverAuthPIN, "code"},
		{airplay.ReceiverProfileAppleTV3, airplay.ReceiverAuthPassword, "password"},
		{airplay.ReceiverProfileUxPlay, airplay.ReceiverAuthNone, "ready"},
	} {
		t.Run(fmt.Sprintf("%s-%s", test.profile, test.auth), func(t *testing.T) {
			t.Parallel()
			secret := code
			if test.auth == airplay.ReceiverAuthNone {
				secret = ""
			}
			receiver, err := airplay.NewReceiverServer(airplay.ReceiverConfig{
				ListenAddress: "127.0.0.1:0", Profile: test.profile, Auth: test.auth, Code: secret,
				AcceptNTPFallback: test.profile == airplay.ReceiverProfileLG,
			})
			if err != nil {
				t.Fatal(err)
			}
			go receiver.Serve(t.Context())
			t.Cleanup(func() { receiver.Close() })
			request := airPlayRequest{Action: "connect", Name: "TV", Host: "127.0.0.1", Port: receiver.Addr().(*net.TCPAddr).Port, LeadMillis: 75}
			play := func(request airPlayRequest, asks string) airPlayReply {
				session := newAirPlaySession(request)
				defer session.cancel()
				reply := session.run(request)
				if reply.State != asks {
					t.Fatalf("connecting gave %+v, want %s", reply, asks)
				}
				if asks != "ready" {
					reply = session.run(airPlayRequest{Action: "code", Code: code})
				}
				if reply.State != "ready" || reply.URL == "" {
					t.Fatalf("not ready: %+v", reply)
				}
				return reply
			}
			reply := play(request, test.asks)
			if test.asks == "code" {
				if reply.Pairing == nil && test.profile == airplay.ReceiverProfileModern {
					t.Fatal("the pairing wasn't kept")
				}
				if reply.Pairing != nil {
					request.Saved = reply.Pairing
					play(request, "ready")
				}
				session := newAirPlaySession(airPlayRequest{Action: "connect", Host: request.Host, Port: request.Port, LeadMillis: 75})
				defer session.cancel()
				session.run(session.request)
				if reply := session.run(airPlayRequest{Action: "code", Code: "1111"}); reply.Error != "It didn't accept the code or password." {
					t.Fatalf("a wrong code gave %+v", reply)
				}
			}
		})
	}
}
